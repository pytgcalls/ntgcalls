//
// Created by Lauren on 04/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <atomic>
#include <memory>
#include <thread>
#include <api/video/i420_buffer.h>
#include <common_video/include/video_frame_buffer_pool.h>
#include <wrtc/models/hdr_mapping.hpp>
#include <wrtc/video_factory/ffmpeg/av_frame_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/placebo_mapper.hpp>
extern "C" {
#include <libavutil/frame.h>
#include <libswscale/swscale.h>
}

namespace ffmpeg {

    class ToneMapper {
        wrtc::models::HdrMapping mapping_;
        PlaceboMapper placebo_;
        webrtc::VideoFrameBufferPool pool_;
        SwsContext* context_ = nullptr;
        std::thread warmup_;
        std::atomic<bool> warming_ = false;
        std::unique_ptr<AVFrame, AVFrameDeleter> warmup_input_;
        std::unique_ptr<AVFrame, AVFrameDeleter> warmup_output_;
        int width_ = 0;
        int height_ = 0;

        static void prepare_output(AVFrame* output, int width, int height);

        bool ready(const AVFrame* frame);

        void warm();

        webrtc::scoped_refptr<webrtc::I420BufferInterface> map_on_gpu(const AVFrame* frame);

    public:
        explicit ToneMapper(wrtc::models::HdrMapping mapping);

        ToneMapper(const ToneMapper&) = delete;

        ToneMapper& operator=(const ToneMapper&) = delete;

        ~ToneMapper();

        static bool is_hdr(const AVFrame* frame);

        static bool needs_mapping(const AVFrame* frame);

        static void mark_bt709(AVFrame* frame);

        static void mark_sdr(AVFrame* frame);

        webrtc::scoped_refptr<webrtc::I420BufferInterface> map(const AVFrame* frame);
    };

} // ffmpeg
#endif
