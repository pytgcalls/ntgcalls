//
// Created by Lauren on 04/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <memory>
#include <api/video/video_frame_buffer.h>
#include <wrtc/video_factory/ffmpeg/hardware_frame.hpp>
extern "C" {
#include <libavutil/frame.h>
}

namespace ffmpeg {

    class HardwareDownloader;

    class HardwareFrameBuffer: public webrtc::VideoFrameBuffer {
        std::shared_ptr<HardwareFrame> frame_;
        std::shared_ptr<HardwareDownloader> downloader_;
        int width_;
        int height_;

    public:
        HardwareFrameBuffer(std::shared_ptr<HardwareFrame> frame, std::shared_ptr<HardwareDownloader> downloader, int width, int height);

        static webrtc::scoped_refptr<HardwareFrameBuffer> create(const AVFrame* frame, std::shared_ptr<HardwareDownloader> downloader);

        static bool supported(AVPixelFormat format);

        static bool transfer(const AVFrame* frame, AVFrame* destination);

        static webrtc::scoped_refptr<webrtc::VideoFrameBuffer> convert(const AVFrame* frame);

        [[nodiscard]] Type type() const override;

        [[nodiscard]] int width() const override;

        [[nodiscard]] int height() const override;

        webrtc::scoped_refptr<webrtc::I420BufferInterface> ToI420() override;

        webrtc::scoped_refptr<VideoFrameBuffer> CropAndScale(int offset_x, int offset_y, int crop_width, int crop_height, int scaled_width, int scaled_height) override;

        [[nodiscard]] const AVFrame* frame() const;

        [[nodiscard]] bool converts_on_gpu() const;

        void prescale(int width, int height) const;

        void prepare(int width, int height, bool download) const;

        bool scaled(int width, int height, AVFrame* output) const;
    };

} // ffmpeg
#endif
