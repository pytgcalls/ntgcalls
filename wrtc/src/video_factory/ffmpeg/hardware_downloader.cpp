//
// Created by Lauren on 04/12/26.
//

#ifndef IS_ANDROID
#include <api/video/i010_buffer.h>
#include <wrtc/video_factory/ffmpeg/av_frame_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_downloader.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_frame.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_frame_buffer.hpp>

namespace ffmpeg {
    HardwareDownloader::HardwareDownloader(const wrtc::models::HdrMapping mapping): scaler_(mapping), tone_mapper_(mapping) {}

    HardwareDownloader::~HardwareDownloader() {
        {
            const std::lock_guard lock(queue_mutex_);
            running_ = false;
        }
        condition_.notify_one();
        if (worker_.joinable()) {
            worker_.join();
        }
    }

    void HardwareDownloader::prepare(const std::shared_ptr<HardwareFrame>& frame, const int width, const int height) {
        {
            const std::lock_guard lock(queue_mutex_);
            pending_ = frame;
            pending_width_ = width;
            pending_height_ = height;
            if (!worker_.joinable()) {
                worker_ = std::thread(&HardwareDownloader::run, this);
            }
        }
        condition_.notify_one();
    }

    void HardwareDownloader::run() {
        while (true) {
            std::shared_ptr<HardwareFrame> frame;
            int width;
            int height;
            {
                std::unique_lock lock(queue_mutex_);
                while (running_ && pending_.expired()) {
                    condition_.wait(lock);
                }
                if (!running_) {
                    return;
                }
                frame = pending_.lock();
                pending_.reset();
                width = pending_width_;
                height = pending_height_;
            }
            if (frame) {
                frame->download(*this, width, height);
            }
        }
    }

    bool HardwareDownloader::scale(const AVFrame* frame, const int width, const int height, AVFrame* output) {
        const std::lock_guard lock(scaler_mutex_);
        if (!gpu_scaling_ || (width >= frame->width && height >= frame->height && !scaler_.converts_colors(frame))) {
            return false;
        }
        if (scaler_.scale(frame, width, height, ToneMapper::needs_mapping(frame) && !scaler_.converts_colors(frame) ? AV_PIX_FMT_P010LE : AV_PIX_FMT_NV12, output)) {
            return true;
        }
        gpu_scaling_ = false;
        scaler_.reset();
        return false;
    }

    std::unique_ptr<AVFrame, AVFrameDeleter> HardwareDownloader::prescale(const AVFrame* frame, const int width, const int height) {
        std::unique_ptr<AVFrame, AVFrameDeleter> scaled(av_frame_alloc());
        if (!scaled || !scale(frame, width, height, scaled.get())) {
            return nullptr;
        }
        return scaled;
    }

    webrtc::scoped_refptr<webrtc::I420BufferInterface> HardwareDownloader::download(const AVFrame* frame, const AVFrame* scaled, const int width, const int height) {
        const std::lock_guard lock(mutex_);
        width_ = width;
        height_ = height;
        const std::unique_ptr<AVFrame, AVFrameDeleter> rescaled(av_frame_alloc());
        const std::unique_ptr<AVFrame, AVFrameDeleter> software(av_frame_alloc());
        if (!rescaled || !software) {
            return nullptr;
        }
        const AVFrame* source = frame;
        if (scaled) {
            source = scaled;
        } else if (scale(frame, width, height, rescaled.get())) {
            source = rescaled.get();
        }
        if (!HardwareFrameBuffer::transfer(source, software.get())) {
            return nullptr;
        }
        webrtc::scoped_refptr<webrtc::VideoFrameBuffer> buffer;
        if (ToneMapper::needs_mapping(source) && av_frame_copy_props(software.get(), source) >= 0) {
            buffer = tone_mapper_.map(software.get(), pool_);
        }
        if (!buffer) {
            buffer = HardwareFrameBuffer::convert(software.get());
        }
        if (!buffer) {
            return nullptr;
        }
        if (buffer->width() != width || buffer->height() != height) {
            buffer = buffer->Scale(width, height);
        }
        return buffer->ToI420();
    }

    webrtc::scoped_refptr<webrtc::I420BufferInterface> HardwareDownloader::tone_map(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& source, const AVFrame* properties, const int width, const int height) {
        const auto* original = source->GetI010();
        if (!original) {
            return source->Scale(width, height)->ToI420();
        }
        webrtc::scoped_refptr<webrtc::VideoFrameBuffer> scaled = source;
        if (source->width() != width || source->height() != height) {
            const auto resized = webrtc::I010Buffer::Create(width, height);
            resized->ScaleFrom(*original);
            scaled = resized;
        }
        const auto* buffer = scaled->GetI010();
        const std::unique_ptr<AVFrame, AVFrameDeleter> frame(av_frame_alloc());
        if (!frame || av_frame_copy_props(frame.get(), properties) < 0) {
            return scaled->ToI420();
        }
        frame->format = AV_PIX_FMT_YUV420P10LE;
        frame->width = buffer->width();
        frame->height = buffer->height();
        frame->data[0] = reinterpret_cast<uint8_t*>(const_cast<uint16_t*>(buffer->DataY()));
        frame->data[1] = reinterpret_cast<uint8_t*>(const_cast<uint16_t*>(buffer->DataU()));
        frame->data[2] = reinterpret_cast<uint8_t*>(const_cast<uint16_t*>(buffer->DataV()));
        frame->linesize[0] = buffer->StrideY() * 2;
        frame->linesize[1] = buffer->StrideU() * 2;
        frame->linesize[2] = buffer->StrideV() * 2;
        const std::lock_guard lock(mutex_);
        if (const auto mapped = tone_mapper_.map(frame.get(), pool_)) {
            return mapped;
        }
        return scaled->ToI420();
    }

    bool HardwareDownloader::converts_colors(const AVFrame* frame) const {
        return scaler_.converts_colors(frame);
    }

    int HardwareDownloader::width() const {
        return width_;
    }

    int HardwareDownloader::height() const {
        return height_;
    }
} // ffmpeg
#endif
