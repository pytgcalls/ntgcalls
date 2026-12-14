//
// Created by Lauren on 05/12/26.
//

#ifndef IS_ANDROID
#include <rtc_base/logging.h>
#include <wrtc/video_factory/ffmpeg/av_frame_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_device.hpp>
#include <wrtc/video_factory/ffmpeg/placebo_mapper.hpp>
extern "C" {
#include <libavfilter/buffersink.h>
#include <libavfilter/buffersrc.h>
#include <libavutil/mem.h>
}

namespace ffmpeg {
    bool PlaceboMapper::create_device() {
        if (device_) {
            return true;
        }
        AVBufferRef* device = nullptr;
        if (const int result = HardwareDevice::create(&device, AV_HWDEVICE_TYPE_VULKAN); result < 0) {
            RTC_LOG(LS_INFO) << "No Vulkan device for the color conversion, converting on the CPU";
            return false;
        }
        device_.reset(device);
        return true;
    }

    bool PlaceboMapper::configure(const AVFrame* frame) {
        reset();
        const AVFilter* filter = avfilter_get_by_name("libplacebo");
        if (!filter || !create_device()) {
            return false;
        }
        graph_.reset(avfilter_graph_alloc());
        if (!graph_) {
            return false;
        }
        source_ = avfilter_graph_alloc_filter(graph_.get(), avfilter_get_by_name("buffer"), "source");
        AVFilterContext* placebo = avfilter_graph_alloc_filter(graph_.get(), filter, "placebo");
        sink_ = avfilter_graph_alloc_filter(graph_.get(), avfilter_get_by_name("buffersink"), "sink");
        if (!source_ || !placebo || !sink_) {
            reset();
            return false;
        }
        placebo->hw_device_ctx = av_buffer_ref(device_.get());
        AVBufferSrcParameters* parameters = av_buffersrc_parameters_alloc();
        if (!parameters || !placebo->hw_device_ctx) {
            av_free(parameters);
            reset();
            return false;
        }
        parameters->format = frame->format;
        parameters->width = frame->width;
        parameters->height = frame->height;
        parameters->time_base = {1, 2};
        parameters->sample_aspect_ratio = {1, 1};
        parameters->color_space = frame->colorspace;
        parameters->color_range = frame->color_range;
        const int result = av_buffersrc_parameters_set(source_, parameters);
        av_free(parameters);
        if (result < 0 ||
            avfilter_init_dict(source_, nullptr) < 0 ||
            avfilter_init_str(placebo, "format=yuv420p:colorspace=bt709:color_primaries=bt709:color_trc=bt709:range=tv:peak_detect=0:fps=1") < 0 ||
            avfilter_init_str(sink_, "pixel_formats=yuv420p") < 0 ||
            avfilter_link(source_, 0, placebo, 0) < 0 ||
            avfilter_link(placebo, 0, sink_, 0) < 0 ||
            avfilter_graph_config(graph_.get(), nullptr) < 0) {
            RTC_LOG(LS_WARNING) << "Unable to convert the colors with libplacebo, converting on the CPU";
            reset();
            return false;
        }
        width_ = frame->width;
        height_ = frame->height;
        format_ = frame->format;
        RTC_LOG(LS_INFO) << "Converting the colors of the " << width_ << "x" << height_ << " video to BT.709 on the GPU with libplacebo";
        return true;
    }

    void PlaceboMapper::reset() {
        graph_.reset();
        source_ = nullptr;
        sink_ = nullptr;
        width_ = 0;
        height_ = 0;
        format_ = AV_PIX_FMT_NONE;
        pts_ = 0;
    }

    bool PlaceboMapper::push(const AVFrame* frame, const int64_t pts) const {
        const std::unique_ptr<AVFrame, AVFrameDeleter> input(av_frame_clone(frame));
        if (!input) {
            return false;
        }
        input->pts = pts;
        input->duration = 1;
        return av_buffersrc_add_frame(source_, input.get()) >= 0;
    }

    bool PlaceboMapper::map(const AVFrame* frame, AVFrame* output) {
        if (unavailable_) {
            return false;
        }
        const bool configured = graph_ && width_ == frame->width && height_ == frame->height && format_ == frame->format;
        if (!configured && !configure(frame)) {
            unavailable_ = true;
            return false;
        }
        const int64_t pts = pts_++ * 2;
        if (!push(frame, pts) || !push(frame, pts + 1)) {
            return false;
        }
        return av_buffersink_get_frame(sink_, output) >= 0;
    }
} // ffmpeg
#endif
