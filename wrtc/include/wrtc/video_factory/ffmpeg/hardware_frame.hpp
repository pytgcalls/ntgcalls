//
// Created by Lauren on 04/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <memory>
#include <mutex>
#include <api/video/video_frame_buffer.h>
#include <wrtc/video_factory/ffmpeg/av_frame_deleter.hpp>

namespace ffmpeg {

    class HardwareDownloader;

    class HardwareFrame {
        std::unique_ptr<AVFrame, AVFrameDeleter> frame_;
        std::mutex mutex_;
        int width_ = 0;
        int height_ = 0;
        webrtc::scoped_refptr<webrtc::I420BufferInterface> converted_;
        std::unique_ptr<AVFrame, AVFrameDeleter> scaled_;

    public:
        explicit HardwareFrame(AVFrame* frame);

        [[nodiscard]] const AVFrame* get() const;

        void prescale(HardwareDownloader& downloader, int width, int height);

        bool scaled(int width, int height, AVFrame* output);

        webrtc::scoped_refptr<webrtc::I420BufferInterface> download(HardwareDownloader& downloader, int width, int height);
    };

} // ffmpeg
#endif
