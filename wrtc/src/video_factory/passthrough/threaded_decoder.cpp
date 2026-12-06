//
// Created by Lauren on 06/12/26.
//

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
            keyframe |= dropped.target && dropped.target->keyframe;
            awaited_ -= dropped.target ? 1 : 0;
        }
        jobs_.clear();
        if (job.target) {
            job.target->keyframe |= keyframe;
        }
        return true;
    }

    bool ThreadedDecoder::decode(DecodeJob job) {
        bool skipped;
        {
            const std::lock_guard lock(queue_mutex_);
            skipped = drop_jobs(job);
            awaited_ += job.target ? 1 : 0;
            jobs_.push_back(std::move(job));
            if (worker_.empty()) {
                worker_ = webrtc::PlatformThread::SpawnJoinable([this] { run(); }, "ThreadedDecoder", webrtc::ThreadAttributes().SetPriority(webrtc::ThreadPriority::kRealtime));
            }
        }
        condition_.notify_one();
        return skipped;
    }

    std::optional<DecodedOutput> ThreadedDecoder::next() {
        std::unique_lock lock(queue_mutex_);
        while (running_ && outputs_.empty() && awaited_ > 0) {
            ready_.wait(lock);
        }
        if (outputs_.empty()) {
            return std::nullopt;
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
            awaited_ = 0;
            generation_++;
        }
        ready_.notify_all();
    }

    void ThreadedDecoder::deliver(const std::optional<DecodeTarget>& target, const uint64_t generation, const bool decoded) {
        {
            const std::lock_guard lock(queue_mutex_);
            if (!target || generation != generation_) {
                return;
            }
            awaited_--;
            if (decoded) {
                outputs_.push_back({*decoded_, *target});
            }
            if (outputs_.size() > kMaxReadyFrames) {
                const bool keyframe = outputs_.front().target.keyframe;
                outputs_.pop_front();
                outputs_.front().target.keyframe |= keyframe;
            }
        }
        ready_.notify_all();
    }

    void ThreadedDecoder::run() {
        while (true) {
            DecodeJob job;
            uint64_t generation;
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
                generation = generation_;
            }
            const std::lock_guard decoder_lock(decoder_mutex_);
            decoded_ = std::nullopt;
            if (decoder_) {
                decoder_->Decode(job.image, 0);
            }
            deliver(job.target, generation, decoded_.has_value());
        }
    }

    int32_t ThreadedDecoder::Decoded(webrtc::VideoFrame& decoded_image) {
        decoded_ = decoded_image;
        return WEBRTC_VIDEO_CODEC_OK;
    }
} // wrtc::video_factory
