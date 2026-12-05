//
// Created by Lauren on 06/12/26.
//

#pragma once

#ifdef IS_MACOS
#include <memory>
#include <wrtc/video_factory/ffmpeg/av_buffer_deleter.hpp>
extern "C" {
#include <libavutil/frame.h>
}

namespace ffmpeg {

    class CoreImageMapper {
        static constexpr double kReferenceWhiteNits = 203.0;
        static constexpr double kDefaultPeakNits = 1000.0;
        static constexpr double kMaxPeakNits = 10000.0;

        void* context_ = nullptr;
        void* color_space_ = nullptr;
        std::unique_ptr<AVBufferRef, AVBufferDeleter> frames_;
        const void* device_ = nullptr;
        int width_ = 0;
        int height_ = 0;
        bool unavailable_ = false;

        static double source_headroom(const AVFrame* frame);

        bool create_context();

        bool configure(const AVFrame* frame, int width, int height);

        bool render(const AVFrame* frame, const AVFrame* output) const;

        void disable();

    public:
        CoreImageMapper() = default;

        CoreImageMapper(const CoreImageMapper&) = delete;

        CoreImageMapper& operator=(const CoreImageMapper&) = delete;

        ~CoreImageMapper();

        bool map(const AVFrame* frame, int width, int height, AVFrame* output);

        void reset();
    };

} // ffmpeg
#endif
