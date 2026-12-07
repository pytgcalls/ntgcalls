//
// Created by Lauren on 04/12/26.
//

#ifndef IS_ANDROID
#include <common_video/include/video_frame_buffer.h>
#include <rtc_base/logging.h>
#include <wrtc/video_factory/ffmpeg/tone_mapper.hpp>

namespace ffmpeg {
    ToneMapper::ToneMapper(const wrtc::models::HdrMapping mapping): mapping_(mapping) {}

    ToneMapper::~ToneMapper() {
        if (warmup_.joinable()) {
            warmup_.join();
        }
        sws_free_context(&context_);
    }

    bool ToneMapper::is_hdr(const AVFrame* frame) {
        return frame->color_trc == AVCOL_TRC_SMPTE2084 || frame->color_trc == AVCOL_TRC_ARIB_STD_B67;
    }

    bool ToneMapper::needs_mapping(const AVFrame* frame) {
        return is_hdr(frame) || frame->color_primaries == AVCOL_PRI_BT2020 || frame->colorspace == AVCOL_SPC_BT2020_NCL || frame->colorspace == AVCOL_SPC_BT2020_CL;
    }

    void ToneMapper::prepare_output(AVFrame* output, const int width, const int height) {
        output->format = AV_PIX_FMT_YUV420P;
        output->width = width;
        output->height = height;
        mark_sdr(output);
    }

    void ToneMapper::mark_bt709(AVFrame* frame) {
        frame->color_primaries = AVCOL_PRI_BT709;
        frame->color_trc = AVCOL_TRC_BT709;
        frame->colorspace = AVCOL_SPC_BT709;
    }

    void ToneMapper::mark_sdr(AVFrame* frame) {
        mark_bt709(frame);
        frame->color_range = AVCOL_RANGE_MPEG;
        frame->chroma_location = AVCHROMA_LOC_LEFT;
    }

    bool ToneMapper::ready(const AVFrame* frame) {
        if (warming_) {
            return false;
        }
        if (warmup_.joinable()) {
            warmup_.join();
        }
        if (context_ && width_ == frame->width && height_ == frame->height) {
            return true;
        }
        if (!context_) {
            context_ = sws_alloc_context();
            if (!context_) {
                return false;
            }
            context_->intent = SWS_INTENT_PERCEPTUAL;
            context_->scaler = SWS_SCALE_BILINEAR;
            context_->threads = 0;
        }
        warmup_input_.reset(av_frame_clone(frame));
        warmup_output_.reset(av_frame_alloc());
        if (!warmup_input_ || !warmup_output_) {
            return false;
        }
        prepare_output(warmup_output_.get(), frame->width, frame->height);
        if (av_frame_get_buffer(warmup_output_.get(), 0) < 0) {
            return false;
        }
        width_ = frame->width;
        height_ = frame->height;
        warming_ = true;
        warmup_ = std::thread(&ToneMapper::warm, this);
        return false;
    }

    void ToneMapper::warm() {
        if (const int result = sws_scale_frame(context_, warmup_output_.get(), warmup_input_.get()); result < 0) {
            RTC_LOG(LS_ERROR) << "Tone mapping failed: " << result;
        }
        warmup_input_.reset();
        warmup_output_.reset();
        warming_ = false;
    }

    webrtc::scoped_refptr<webrtc::I420BufferInterface> ToneMapper::map_on_gpu(const AVFrame* frame) {
        const std::shared_ptr<AVFrame> output(av_frame_alloc(), AVFrameDeleter());
        if (!output || !placebo_.map(frame, output.get())) {
            return nullptr;
        }
        return webrtc::WrapI420Buffer(
            output->width, output->height,
            output->data[0], output->linesize[0],
            output->data[1], output->linesize[1],
            output->data[2], output->linesize[2],
            // ReSharper disable once CppLambdaCaptureNeverUsed
            [output] {}
        );
    }

    webrtc::scoped_refptr<webrtc::I420BufferInterface> ToneMapper::map(const AVFrame* frame, webrtc::VideoFrameBufferPool& pool) {
        if (mapping_ == wrtc::models::HdrMapping::Auto) {
            if (auto buffer = map_on_gpu(frame)) {
                return buffer;
            }
        }
        if (!ready(frame)) {
            return nullptr;
        }
        auto buffer = pool.CreateI420Buffer(frame->width, frame->height);
        const std::unique_ptr<AVFrame, AVFrameDeleter> output(av_frame_alloc());
        if (!buffer || !output) {
            return nullptr;
        }
        prepare_output(output.get(), frame->width, frame->height);
        output->data[0] = buffer->MutableDataY();
        output->data[1] = buffer->MutableDataU();
        output->data[2] = buffer->MutableDataV();
        output->linesize[0] = buffer->StrideY();
        output->linesize[1] = buffer->StrideU();
        output->linesize[2] = buffer->StrideV();
        if (const int result = sws_scale_frame(context_, output.get(), frame); result < 0) {
            RTC_LOG(LS_ERROR) << "Tone mapping failed: " << result;
            return nullptr;
        }
        return buffer;
    }
} // ffmpeg
#endif
