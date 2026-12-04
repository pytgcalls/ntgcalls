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

    class HdrFrameBuffer: public webrtc::VideoFrameBuffer {
        webrtc::scoped_refptr<webrtc::VideoFrameBuffer> source_;
        std::shared_ptr<AVFrame> properties_;
        std::shared_ptr<HardwareDownloader> downloader_;
        int width_;
        int height_;
        std::mutex mutex_;
        webrtc::scoped_refptr<webrtc::I420BufferInterface> converted_;

    public:
        HdrFrameBuffer(webrtc::scoped_refptr<webrtc::VideoFrameBuffer> source, std::shared_ptr<AVFrame> properties, std::shared_ptr<HardwareDownloader> downloader, int width, int height);

        static webrtc::scoped_refptr<HdrFrameBuffer> create(webrtc::scoped_refptr<webrtc::VideoFrameBuffer> source, const AVFrame* frame, std::shared_ptr<HardwareDownloader> downloader);

        [[nodiscard]] Type type() const override;

        [[nodiscard]] int width() const override;

        [[nodiscard]] int height() const override;

        webrtc::scoped_refptr<webrtc::I420BufferInterface> ToI420() override;

        webrtc::scoped_refptr<VideoFrameBuffer> CropAndScale(int offset_x, int offset_y, int crop_width, int crop_height, int scaled_width, int scaled_height) override;
    };

} // ffmpeg
#endif
