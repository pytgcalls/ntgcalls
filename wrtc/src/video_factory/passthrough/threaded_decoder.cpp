//
// Created by Lauren on 06/12/26.
//

#include <algorithm>
#include <utility>
#include <modules/video_coding/include/video_error_codes.h>
#include <wrtc/video_factory/passthrough/threaded_decoder.hpp>

namespace wrtc::video_factory {
    ThreadedDecoder::~ThreadedDecoder() {
        {
            const std::lock_guard lock(queue_mutex_);
            running_ = false;
        }
        condition_.notify_one();
        ready_.notify_all();
        worker_.Finalize();
        reset(nullptr);
    }

    void ThreadedDecoder::reset(std::unique_ptr<webrtc::VideoDecoder> decoder) {
        const std::lock_guard decoder_lock(decoder_mutex_);
        if (decoder_) {
            decoder_->Release();
        }
        decoder_ = std::move(decoder);
        if (decoder_) {
            decoder_->RegisterDecodeCompleteCallback(this);
        }
        clear();
        const std::lock_guard lock(queue_mutex_);
        active_ = decoder_ != nullptr;
    }

    bool ThreadedDecoder::active() {
        const std::lock_guard lock(queue_mutex_);
        return active_;
    }

    bool ThreadedDecoder::drop_jobs(DecodeJob& job) {
        if (job.image._frameType != webrtc::VideoFrameType::kVideoFrameKey || jobs_.size() <= kMaxQueuedFrames) {
            return false;
        }
        bool keyframe = false;
        for (const auto& dropped : jobs_) {
            if (dropped.target) {
                keyframe |= dropped.target->keyframe;
                remove_target(dropped.image.RtpTimestamp());
            }
        }
        queued_ -= jobs_.size();
        jobs_.clear();
        if (job.target) {
            job.target->keyframe |= keyframe;
        }
        return true;
    }

    void ThreadedDecoder::add_target(const uint32_t timestamp, const DecodeTarget target) {
        targets_.emplace_back(timestamp, target);
        if (targets_.size() > kMaxTargets) {
            const bool keyframe = targets_.front().second.keyframe;
            targets_.pop_front();
            targets_.front().second.keyframe |= keyframe;
        }
    }

    void ThreadedDecoder::remove_target(const uint32_t timestamp) {
        if (const auto target = std::ranges::find(targets_, timestamp, &std::pair<uint32_t, DecodeTarget>::first); target != targets_.end()) {
            targets_.erase(target);
        }
    }

    bool ThreadedDecoder::decode(DecodeJob job) {
        bool skipped;
        {
            const std::lock_guard lock(queue_mutex_);
            skipped = drop_jobs(job);
            if (job.target) {
                add_target(job.image.RtpTimestamp(), *job.target);
            }
            queued_++;
            jobs_.push_back(std::move(job));
            if (worker_.empty()) {
                worker_ = webrtc::PlatformThread::SpawnJoinable([this] { run(); }, "ThreadedDecoder", webrtc::ThreadAttributes().SetPriority(webrtc::ThreadPriority::kRealtime));
            }
        }
        condition_.notify_one();
        return skipped;
    }

    std::optional<DecodedOutput> ThreadedDecoder::next(const bool wait) {
        std::unique_lock lock(queue_mutex_);
        while (wait && running_ && outputs_.empty() && queued_ > 0) {
            ready_.wait(lock);
        }
        if (outputs_.empty()) {
            return std::nullopt;
        }
        if (!wait) {
            while (outputs_.size() > 1) {
                const bool keyframe = outputs_.front().target.keyframe;
                outputs_.pop_front();
                outputs_.front().target.keyframe |= keyframe;
            }
        }
        auto output = std::move(outputs_.front());
        outputs_.pop_front();
        return output;
    }

    void ThreadedDecoder::clear() {
        {
            const std::lock_guard lock(queue_mutex_);
            jobs_.clear();
            outputs_.clear();
            targets_.clear();
            queued_ = 0;
            generation_++;
        }
        ready_.notify_all();
    }

    void ThreadedDecoder::push_output(const webrtc::VideoFrame& frame, const DecodeTarget target) {
        outputs_.push_back({frame, target});
        if (outputs_.size() > kMaxReadyFrames) {
            const bool keyframe = outputs_.front().target.keyframe;
            outputs_.pop_front();
            outputs_.front().target.keyframe |= keyframe;
        }
    }

    void ThreadedDecoder::run() {
        while (true) {
            DecodeJob job;
            {
                std::unique_lock lock(queue_mutex_);
                while (running_ && jobs_.empty()) {
                    condition_.wait(lock);
                }
                if (!running_) {
                    return;
                }
                job = std::move(jobs_.front());
                jobs_.pop_front();
                decoding_generation_ = generation_;
            }
            {
                const std::lock_guard decoder_lock(decoder_mutex_);
                if (decoder_) {
                    decoder_->Decode(job.image, 0);
                }
            }
            {
                const std::lock_guard lock(queue_mutex_);
                if (decoding_generation_ == generation_) {
                    queued_--;
                }
            }
            ready_.notify_all();
        }
    }

    int32_t ThreadedDecoder::Decoded(webrtc::VideoFrame& decoded_image) {
        const std::lock_guard lock(queue_mutex_);
        if (decoding_generation_ != generation_) {
            return WEBRTC_VIDEO_CODEC_OK;
        }
        const auto target = std::ranges::find(targets_, decoded_image.rtp_timestamp(), &std::pair<uint32_t, DecodeTarget>::first);
        if (target == targets_.end()) {
            return WEBRTC_VIDEO_CODEC_OK;
        }
        const DecodeTarget found = target->second;
        targets_.erase(target);
        push_output(decoded_image, found);
        return WEBRTC_VIDEO_CODEC_OK;
    }
} // wrtc::video_factory
