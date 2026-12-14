//
// Created by Lauren on 05/12/26.
//

#include <format>
#include <rtc_base/logging.h>
#include <wrtc/video_factory/encoded_frame_size.hpp>
#include <wrtc/video_factory/video_report.hpp>

namespace wrtc::video_factory {
    VideoReport::VideoReport(std::string action, std::string role, std::string codec): action_(std::move(action)), role_(std::move(role)), codec_(std::move(codec)) {}

    void VideoReport::add(const webrtc::EncodedImage& image, const int64_t now_us, const std::string& source, const std::optional<uint32_t> allowed_bps) {
        const std::lock_guard lock(mutex_);
        if (last_rtp_timestamp_ != image.RtpTimestamp()) {
            last_rtp_timestamp_ = image.RtpTimestamp();
            frames_++;
        }
        bytes_ += image.size();
        EncodedFrameSize::track(image, width_, height_);
        if (window_start_us_ < 0) {
            window_start_us_ = now_us;
            source_ = source;
            return;
        }
        const int64_t elapsed_us = now_us - window_start_us_;
        if (elapsed_us < kIntervalUs && source == source_) {
            return;
        }
        if (elapsed_us > 0) {
            log(static_cast<double>(elapsed_us) / 1000000.0, allowed_bps);
        }
        source_ = source;
        window_start_us_ = now_us;
        frames_ = 0;
        bytes_ = 0;
    }

    void VideoReport::log(const double seconds, const std::optional<uint32_t> allowed_bps) const {
        const double mbps = static_cast<double>(bytes_) * 8.0 / seconds / 1000000.0;
        const auto bitrate = allowed_bps ? std::format("{:.2f} Mbps of {:.2f} Mbps allowed", mbps, static_cast<double>(*allowed_bps) / 1000000.0) : std::format("{:.2f} Mbps", mbps);
        RTC_LOG(LS_VERBOSE) << std::format("{} {} {}x{} at {:.1f} fps, {}, {} {}", action_, codec_, width_, height_, static_cast<double>(frames_) / seconds, bitrate, role_, source_);
    }
} // wrtc::video_factory
