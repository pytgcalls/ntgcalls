//
// Created by Lauren on 04/12/26.
//

#ifndef IS_ANDROID
#include <wrtc/video_factory/ffmpeg/hardware_downloader.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_frame.hpp>

namespace ffmpeg {
    HardwareFrame::HardwareFrame(AVFrame* frame): frame_(frame) {}

    const AVFrame* HardwareFrame::get() const {
        return frame_.get();
    }

    void HardwareFrame::prescale(HardwareDownloader& downloader, const int width, const int height) {
        const std::lock_guard lock(mutex_);
        scaled_ = downloader.prescale(frame_.get(), width, height);
    }

    bool HardwareFrame::scaled(const int width, const int height, AVFrame* output) {
        const std::lock_guard lock(mutex_);
        return scaled_ && scaled_->width == width && scaled_->height == height && av_frame_ref(output, scaled_.get()) >= 0;
    }

    webrtc::scoped_refptr<webrtc::I420BufferInterface> HardwareFrame::download(HardwareDownloader& downloader, const int width, const int height) {
        const std::lock_guard lock(mutex_);
        if (converted_ && width_ == width && height_ == height) {
            return converted_;
        }
        const bool prescaled = scaled_ && scaled_->width == width && scaled_->height == height;
        converted_ = downloader.download(frame_.get(), prescaled ? scaled_.get() : nullptr, width, height);
        scaled_.reset();
        width_ = width;
        height_ = height;
        return converted_;
    }
} // ffmpeg
#endif
