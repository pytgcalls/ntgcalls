//
// Created by Lauren on 04/12/26.
//

#ifndef IS_ANDROID
#include <rtc_base/logging.h>
#include <wrtc/video_factory/ffmpeg/hardware_scaler.hpp>
#include <wrtc/video_factory/ffmpeg/tone_mapper.hpp>
extern "C" {
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/mem.h>
#include <libavutil/pixdesc.h>
}

namespace ffmpeg {
    HardwareScaler::HardwareScaler(const wrtc::models::HdrMapping mapping): mapping_(mapping) {}

    const char* HardwareScaler::filter_name(const AVHWDeviceType type) {
        switch (type) {
        case AV_HWDEVICE_TYPE_VAAPI:
            return "scale_vaapi";
        case AV_HWDEVICE_TYPE_CUDA:
            return "scale_cuda";
        case AV_HWDEVICE_TYPE_D3D11VA:
            return "scale_d3d11";
        case AV_HWDEVICE_TYPE_D3D12VA:
            return "scale_d3d12";
        case AV_HWDEVICE_TYPE_AMF:
            return "vpp_amf";
        case AV_HWDEVICE_TYPE_VIDEOTOOLBOX:
            return "scale_vt";
        default:
            return nullptr;
        }
    }

    bool HardwareScaler::converts_colors(const AVFrame* frame) const {
        if (mapping_ != wrtc::models::HdrMapping::Auto || !frame->hw_frames_ctx || !ToneMapper::needs_mapping(frame)) {
            return false;
        }
        switch (reinterpret_cast<const AVHWFramesContext*>(frame->hw_frames_ctx->data)->device_ctx->type) {
        case AV_HWDEVICE_TYPE_VIDEOTOOLBOX:
        case AV_HWDEVICE_TYPE_AMF:
            return true;
        case AV_HWDEVICE_TYPE_VAAPI:
            return !ToneMapper::is_hdr(frame);
        default:
            return false;
        }
    }

    std::string HardwareScaler::arguments(const AVHWDeviceType type, const int width, const int height, const AVPixelFormat format, const bool colors) {
        std::string size = "w=" + std::to_string(width) + ":h=" + std::to_string(height);
        if (type == AV_HWDEVICE_TYPE_D3D11VA) {
            size = "width=" + std::to_string(width) + ":height=" + std::to_string(height);
        }
        const std::string output = ":format=" + std::string(av_get_pix_fmt_name(format));
        if (type == AV_HWDEVICE_TYPE_VIDEOTOOLBOX) {
            return colors ? size + output + ":color_primaries=bt709:color_transfer=bt709:color_matrix=bt709" : size;
        }
        if (type == AV_HWDEVICE_TYPE_VAAPI && colors) {
            return size + output + ":out_color_matrix=bt709:out_color_primaries=bt709:out_color_transfer=bt709:out_range=tv";
        }
        if (type == AV_HWDEVICE_TYPE_AMF && colors) {
            return size + output + ":color_profile=bt709:out_primaries=bt709:out_trc=bt709:out_color_range=studio";
        }
        return size + output;
    }

    bool HardwareScaler::configure(const AVFrame* frame, const int width, const int height, const AVPixelFormat format) {
        reset();
        const auto* frames = reinterpret_cast<const AVHWFramesContext*>(frame->hw_frames_ctx->data);
        const char* name = filter_name(frames->device_ctx->type);
        const AVFilter* filter = name ? avfilter_get_by_name(name) : nullptr;
        if (!filter || (frames->device_ctx->type == AV_HWDEVICE_TYPE_VIDEOTOOLBOX && frames->sw_format != format && !converts_colors(frame))) {
            return false;
        }
        graph_.reset(avfilter_graph_alloc());
        if (!graph_) {
            return false;
        }
        source_ = avfilter_graph_alloc_filter(graph_.get(), avfilter_get_by_name("buffer"), "source");
        AVFilterContext* scaler = avfilter_graph_alloc_filter(graph_.get(), filter, "scale");
        sink_ = avfilter_graph_alloc_filter(graph_.get(), avfilter_get_by_name("buffersink"), "sink");
        if (!source_ || !scaler || !sink_) {
            reset();
            return false;
        }
        AVBufferSrcParameters* parameters = av_buffersrc_parameters_alloc();
        if (!parameters) {
            reset();
            return false;
        }
        parameters->format = frame->format;
        parameters->width = frame->width;
        parameters->height = frame->height;
        parameters->time_base = {1, 90000};
        parameters->sample_aspect_ratio = {1, 1};
        parameters->hw_frames_ctx = frame->hw_frames_ctx;
        const int result = av_buffersrc_parameters_set(source_, parameters);
        av_free(parameters);
        if (result < 0 ||
            avfilter_init_dict(source_, nullptr) < 0 ||
            avfilter_init_str(scaler, arguments(frames->device_ctx->type, width, height, format, converts_colors(frame)).c_str()) < 0 ||
            avfilter_init_dict(sink_, nullptr) < 0 ||
            avfilter_link(source_, 0, scaler, 0) < 0 ||
            avfilter_link(scaler, 0, sink_, 0) < 0 ||
            avfilter_graph_config(graph_.get(), nullptr) < 0) {
            RTC_LOG(LS_WARNING) << "Unable to scale the " << av_hwdevice_get_type_name(frames->device_ctx->type) << " frames with " << name;
            reset();
            return false;
        }
        frames_ = frame->hw_frames_ctx->data;
        source_width_ = frame->width;
        source_height_ = frame->height;
        width_ = width;
        height_ = height;
        format_ = format;
        colors_ = converts_colors(frame);
        RTC_LOG(LS_INFO) << "Scaling the " << av_hwdevice_get_type_name(frames->device_ctx->type) << " frames to " << width << "x" << height << " with " << name;
        return true;
    }

    bool HardwareScaler::scale(const AVFrame* frame, const int width, const int height, const AVPixelFormat format, AVFrame* output) {
        if (!frame->hw_frames_ctx) {
            return false;
        }
#ifdef IS_MACOS
        if (format == AV_PIX_FMT_NV12 && mapping_ == wrtc::models::HdrMapping::Auto && mapper_.map(frame, width, height, output)) {
            return true;
        }
#endif
        const bool configured = graph_ && frames_ == frame->hw_frames_ctx->data && source_width_ == frame->width && source_height_ == frame->height && width_ == width && height_ == height && format_ == format && colors_ == converts_colors(frame);
        if (!configured && !configure(frame, width, height, format)) {
            return false;
        }
        if (av_buffersrc_add_frame_flags(source_, const_cast<AVFrame*>(frame), AV_BUFFERSRC_FLAG_KEEP_REF) < 0) {
            return false;
        }
        if (av_buffersink_get_frame(sink_, output) < 0) {
            return false;
        }
        if (colors_) {
            ToneMapper::mark_sdr(output);
        }
        return true;
    }

    void HardwareScaler::reset() {
        graph_.reset();
        source_ = nullptr;
        sink_ = nullptr;
        frames_ = nullptr;
        source_width_ = 0;
        source_height_ = 0;
        width_ = 0;
        height_ = 0;
        format_ = AV_PIX_FMT_NONE;
        colors_ = false;
#ifdef IS_MACOS
        mapper_.reset();
#endif
    }
} // ffmpeg
#endif
