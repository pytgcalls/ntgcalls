//
// Created by Lauren on 06/12/26.
//

#pragma once

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <api/video_codecs/video_decoder.h>
#include <rtc_base/platform_thread.h>
#include <wrtc/video_factory/passthrough/decode_job.hpp>
#include <wrtc/video_factory/passthrough/decoded_output.hpp>

namespace wrtc::video_factory {
    class ThreadedDecoder final: public webrtc::DecodedImageCallback {
        static constexpr size_t kMaxReadyFrames = 2;

        std::mutex decoder_mutex_;
        std::unique_ptr<webrtc::VideoDecoder> decoder_;
        std::optional<webrtc::VideoFrame> decoded_;
        std::mutex queue_mutex_;
        std::condition_variable condition_;
        std::condition_variable ready_;
        std::deque<DecodeJob> jobs_;
        std::deque<DecodedOutput> outputs_;
        uint64_t generation_ = 0;
        size_t awaited_ = 0;
        bool active_ = false;
        bool running_ = true;
        webrtc::PlatformThread worker_;

        bool drop_jobs(DecodeJob& job);

        void deliver(const std::optional<DecodeTarget>& target, uint64_t generation, bool decoded);

        void run();

    public:
        static constexpr size_t kMaxQueuedFrames = 60;

        ThreadedDecoder() = default;

        ThreadedDecoder(const ThreadedDecoder&) = delete;

        ThreadedDecoder& operator=(const ThreadedDecoder&) = delete;

        ~ThreadedDecoder() override;

        void reset(std::unique_ptr<webrtc::VideoDecoder> decoder);

        [[nodiscard]] bool active();

        bool decode(DecodeJob job);

        std::optional<DecodedOutput> next();

        void clear();

        int32_t Decoded(webrtc::VideoFrame& decoded_image) override;
    };
} // wrtc::video_factory
