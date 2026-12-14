//
// Created by Lauren on 05/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <memory>
#include <wrtc/video_factory/ffmpeg/av_buffer_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/av_filter_graph_deleter.hpp>
extern "C" {
#include <libavutil/frame.h>
}

namespace ffmpeg {

    class PlaceboMapper {
        std::unique_ptr<AVBufferRef, AVBufferDeleter> device_;
        std::unique_ptr<AVFilterGraph, AVFilterGraphDeleter> graph_;
        AVFilterContext* source_ = nullptr;
        AVFilterContext* sink_ = nullptr;
        int width_ = 0;
        int height_ = 0;
        int format_ = AV_PIX_FMT_NONE;
        int64_t pts_ = 0;
        bool unavailable_ = false;

        bool create_device();

        bool configure(const AVFrame* frame);

        void reset();

        bool push(const AVFrame* frame, int64_t pts) const;

    public:
        bool map(const AVFrame* frame, AVFrame* output);
    };

} // ffmpeg
#endif
