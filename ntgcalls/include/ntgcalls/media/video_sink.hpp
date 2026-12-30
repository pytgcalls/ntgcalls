//
// Created by Lauren on 27/09/24.
//

#pragma once

// i420 VIDEO CODEC SPECIFICATION
// Frame Time: 1000 / FPS ms
// Max FPS: 60
// Max Height: 1280
// Max Width: 1280
// FrameSize: A YUV frame size for a Width * Height resolution image,
// where Y (luminance) and UV (chrominance) components are combined with a 3:2 pixel ratio.

#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <api/video/color_space.h>
#include <ntgcalls/media/base_sink.hpp>
#include <ntgcalls/media/media_description.hpp>
#include <wrtc/models/codec.hpp>

namespace ntgcalls::media {

    class VideoSink: public BaseSink {
        std::shared_ptr<const VideoDescription> description_;
        mutable std::mutex description_mutex_;
        std::atomic<double> source_frame_rate_ = 0;
        std::atomic<bool> source_reordered_ = false;
        std::optional<webrtc::ColorSpace> source_color_space_;
        mutable std::mutex source_color_space_mutex_;
        std::optional<wrtc::models::Codec> source_codec_;
        std::optional<wrtc::models::Codec> applied_codec_;
        mutable std::mutex source_codec_mutex_;

    protected:
        std::shared_ptr<const VideoDescription> description() const;

        [[nodiscard]] double source_frame_rate() const;

        [[nodiscard]] bool source_reordered() const;

        [[nodiscard]] std::optional<webrtc::ColorSpace> source_color_space() const;

    public:
        static constexpr double kFrameRateTolerance = 0.5;

        bool set_config(const std::optional<VideoDescription>& desc);

        std::optional<VideoDescription> get_config() const;

        void set_source_frame_rate(double fps);

        void set_source_reordered(bool reordered);

        void set_source_color_space(const webrtc::ColorSpace& color_space);

        void set_source_codec(const std::optional<wrtc::models::Codec>& codec);

        [[nodiscard]] bool source_codec_changed() const;

        std::optional<wrtc::models::Codec> apply_source_codec();

        std::chrono::nanoseconds frame_time() override;

        int64_t frame_size() override;

        uint8_t frame_rate() override;
    };

} // ntgcalls::media
