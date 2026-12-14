//
// Created by Lauren on 04/12/26.
//

#ifndef IS_ANDROID
#include <api/make_ref_counted.h>
#include <wrtc/video_factory/ffmpeg/hardware_downloader.hpp>
#include <wrtc/video_factory/ffmpeg/hdr_frame_buffer.hpp>

namespace ffmpeg {
    HdrFrameBuffer::HdrFrameBuffer(webrtc::scoped_refptr<webrtc::VideoFrameBuffer> source, std::shared_ptr<AVFrame> properties, std::shared_ptr<HardwareDownloader> downloader, const int width, const int height):
    source_(std::move(source)), properties_(std::move(properties)), downloader_(std::move(downloader)), width_(width), height_(height) {}

    webrtc::scoped_refptr<HdrFrameBuffer> HdrFrameBuffer::create(webrtc::scoped_refptr<webrtc::VideoFrameBuffer> source, const AVFrame* frame, std::shared_ptr<HardwareDownloader> downloader) {
        std::shared_ptr<AVFrame> properties(av_frame_alloc(), AVFrameDeleter());
        if (!properties || av_frame_copy_props(properties.get(), frame) < 0) {
            return nullptr;
        }
        const int width = source->width();
        const int height = source->height();
        return webrtc::make_ref_counted<HdrFrameBuffer>(std::move(source), std::move(properties), std::move(downloader), width, height);
    }

    webrtc::VideoFrameBuffer::Type HdrFrameBuffer::type() const {
        return Type::kNative;
    }

    int HdrFrameBuffer::width() const {
        return width_;
    }

    int HdrFrameBuffer::height() const {
        return height_;
    }

    webrtc::scoped_refptr<webrtc::I420BufferInterface> HdrFrameBuffer::ToI420() {
        const std::lock_guard lock(mutex_);
        if (!converted_) {
            converted_ = downloader_->tone_map(source_, properties_.get(), width_, height_);
        }
        return converted_;
    }

    webrtc::scoped_refptr<webrtc::VideoFrameBuffer> HdrFrameBuffer::CropAndScale(const int offset_x, const int offset_y, const int crop_width, const int crop_height, const int scaled_width, const int scaled_height) {
        if (offset_x == 0 && offset_y == 0 && crop_width == width_ && crop_height == height_) {
            return webrtc::make_ref_counted<HdrFrameBuffer>(source_, properties_, downloader_, scaled_width, scaled_height);
        }
        return VideoFrameBuffer::CropAndScale(offset_x, offset_y, crop_width, crop_height, scaled_width, scaled_height);
    }
} // ffmpeg
#endif
