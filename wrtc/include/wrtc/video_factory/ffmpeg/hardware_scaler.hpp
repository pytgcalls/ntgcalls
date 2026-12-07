//
// Created by Lauren on 04/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <memory>
#include <string>
#include <wrtc/models/hdr_mapping.hpp>
#include <wrtc/video_factory/ffmpeg/av_filter_graph_deleter.hpp>
#ifdef IS_MACOS
#include <wrtc/video_factory/ffmpeg/core_image_mapper.hpp>
#endif
extern "C" {
#include <libavutil/frame.h>
#include <libavutil/hwcontext.h>
}

namespace ffmpeg {

    class HardwareScaler {
        wrtc::models::HdrMapping mapping_;
        std::unique_ptr<AVFilterGraph, AVFilterGraphDeleter> graph_;
        AVFilterContext* source_ = nullptr;
        AVFilterContext* sink_ = nullptr;
        const void* frames_ = nullptr;
        int source_width_ = 0;
        int source_height_ = 0;
        int width_ = 0;
        int height_ = 0;
        AVPixelFormat format_ = AV_PIX_FMT_NONE;
        bool colors_ = false;
#ifdef IS_MACOS
        CoreImageMapper mapper_;
#endif

        static std::string arguments(AVHWDeviceType type, int width, int height, AVPixelFormat format, bool colors);

        bool configure(const AVFrame* frame, int width, int height, AVPixelFormat format);

    public:
        explicit HardwareScaler(wrtc::models::HdrMapping mapping = wrtc::models::HdrMapping::Auto);

        static const char* filter_name(AVHWDeviceType type);

        [[nodiscard]] bool converts_colors(const AVFrame* frame) const;

        bool scale(const AVFrame* frame, int width, int height, AVPixelFormat format, AVFrame* output);

        void reset();
    };

} // ffmpeg
#endif
