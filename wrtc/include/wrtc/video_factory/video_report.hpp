//
// Created by Lauren on 05/12/26.
//

#pragma once

#include <mutex>
#include <optional>
#include <string>
#include <api/video/encoded_image.h>

namespace wrtc::video_factory {
    class VideoReport {
        static constexpr int64_t kIntervalUs = 5000000;

        std::string action_;
        std::string role_;
        std::string codec_;
        std::mutex mutex_;
        int64_t window_start_us_ = -1;
        size_t frames_ = 0;
        std::optional<uint32_t> last_rtp_timestamp_;
        size_t bytes_ = 0;
        uint16_t width_ = 0;
        uint16_t height_ = 0;
        std::string source_;

        void log(double seconds, std::optional<uint32_t> allowed_bps) const;

    public:
        VideoReport(std::string action, std::string role, std::string codec);

        void add(const webrtc::EncodedImage& image, int64_t now_us, const std::string& source, std::optional<uint32_t> allowed_bps);
    };
} // wrtc::video_factory
