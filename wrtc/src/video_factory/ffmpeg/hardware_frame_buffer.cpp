//
// Created by Lauren on 04/12/26.
//

#ifndef IS_ANDROID
#include <api/make_ref_counted.h>
#include <api/video/i420_buffer.h>
#include <libyuv/convert.h>
#include <wrtc/video_factory/ffmpeg/av_frame_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_downloader.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_frame_buffer.hpp>
#include <wrtc/video_factory/ffmpeg/tone_mapper.hpp>
extern "C" {
#include <libavutil/hwcontext.h>
}

namespace ffmpeg {
    HardwareFrameBuffer::HardwareFrameBuffer(std::shared_ptr<HardwareFrame> frame, std::shared_ptr<HardwareDownloader> downloader, const int width, const int height):
    frame_(std::move(frame)), downloader_(std::move(downloader)), width_(width), height_(height) {}

    webrtc::scoped_refptr<HardwareFrameBuffer> HardwareFrameBuffer::create(const AVFrame* frame, std::shared_ptr<HardwareDownloader> downloader) {
        AVFrame* clone = av_frame_clone(frame);
        if (!clone) {
            return nullptr;
        }
        auto shared = std::make_shared<HardwareFrame>(clone);
        return webrtc::make_ref_counted<HardwareFrameBuffer>(std::move(shared), std::move(downloader), frame->width, frame->height);
    }

    bool HardwareFrameBuffer::supported(const AVPixelFormat format) {
        return format == AV_PIX_FMT_NV12 || format == AV_PIX_FMT_P010LE;
    }

    bool HardwareFrameBuffer::transfer(const AVFrame* frame, AVFrame* destination) {
        destination->format = reinterpret_cast<AVHWFramesContext*>(frame->hw_frames_ctx->data)->sw_format;
        destination->width = frame->width;
        destination->height = frame->height;
        if (av_frame_get_buffer(destination, 0) < 0) {
            av_frame_unref(destination);
            return false;
        }
        if (av_hwframe_transfer_data(destination, frame, 0) < 0) {
            av_frame_unref(destination);
            return false;
        }
        return true;
    }

    webrtc::scoped_refptr<webrtc::VideoFrameBuffer> HardwareFrameBuffer::convert(const AVFrame* frame) {
        if (frame->format == AV_PIX_FMT_NV12) {
            const auto buffer = webrtc::I420Buffer::Create(frame->width, frame->height);
            libyuv::NV12ToI420(
                frame->data[0], frame->linesize[0],
                frame->data[1], frame->linesize[1],
                buffer->MutableDataY(), buffer->StrideY(),
                buffer->MutableDataU(), buffer->StrideU(),
                buffer->MutableDataV(), buffer->StrideV(),
                frame->width, frame->height
            );
            return buffer;
        }
        if (frame->format == AV_PIX_FMT_P010LE) {
            const auto buffer = webrtc::I420Buffer::Create(frame->width, frame->height);
            libyuv::P010ToI420(
                reinterpret_cast<const uint16_t*>(frame->data[0]), frame->linesize[0] / 2,
                reinterpret_cast<const uint16_t*>(frame->data[1]), frame->linesize[1] / 2,
                buffer->MutableDataY(), buffer->StrideY(),
                buffer->MutableDataU(), buffer->StrideU(),
                buffer->MutableDataV(), buffer->StrideV(),
                frame->width, frame->height
            );
            return buffer;
        }
        return nullptr;
    }

    webrtc::VideoFrameBuffer::Type HardwareFrameBuffer::type() const {
        return Type::kNative;
    }

    int HardwareFrameBuffer::width() const {
        return width_;
    }

    int HardwareFrameBuffer::height() const {
        return height_;
    }

    webrtc::scoped_refptr<webrtc::I420BufferInterface> HardwareFrameBuffer::ToI420() {
        return frame_->download(*downloader_, width_, height_);
    }

    webrtc::scoped_refptr<webrtc::VideoFrameBuffer> HardwareFrameBuffer::CropAndScale(const int offset_x, const int offset_y, const int crop_width, const int crop_height, const int scaled_width, const int scaled_height) {
        if (offset_x == 0 && offset_y == 0 && crop_width == width_ && crop_height == height_) {
            return webrtc::make_ref_counted<HardwareFrameBuffer>(frame_, downloader_, scaled_width, scaled_height);
        }
        return VideoFrameBuffer::CropAndScale(offset_x, offset_y, crop_width, crop_height, scaled_width, scaled_height);
    }

    const AVFrame* HardwareFrameBuffer::frame() const {
        return frame_->get();
    }

    void HardwareFrameBuffer::prescale(const int width, const int height) const {
        frame_->prescale(*downloader_, width, height);
    }

    bool HardwareFrameBuffer::converts_on_gpu() const {
        return !ToneMapper::needs_mapping(frame()) || downloader_->converts_colors(frame());
    }

    void HardwareFrameBuffer::prepare(const int width, const int height, const bool download) const {
        downloader_->prepare(frame_, width, height, download);
    }

    bool HardwareFrameBuffer::scaled(const int width, const int height, AVFrame* output) const {
        return frame_->scaled(width, height, output);
    }
} // ffmpeg
#endif
