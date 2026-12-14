//
// Created by Lauren on 06/12/26.
//

#ifdef IS_MACOS
#import <CoreImage/CoreImage.h>
#import <CoreVideo/CoreVideo.h>
#include <algorithm>
#include <rtc_base/logging.h>
#include <wrtc/video_factory/ffmpeg/core_image_mapper.hpp>
#include <wrtc/video_factory/ffmpeg/tone_mapper.hpp>
extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_videotoolbox.h>
#include <libavutil/mastering_display_metadata.h>
}

namespace ffmpeg {
    CoreImageMapper::~CoreImageMapper() {
        reset();
        if (context_) {
            CFRelease(context_);
        }
        if (color_space_) {
            CGColorSpaceRelease(static_cast<CGColorSpaceRef>(color_space_));
        }
    }

    double CoreImageMapper::source_headroom(const AVFrame* frame) {
        double peak = kDefaultPeakNits;
        if (const auto* light = av_frame_get_side_data(frame, AV_FRAME_DATA_CONTENT_LIGHT_LEVEL)) {
            if (const auto* level = reinterpret_cast<const AVContentLightMetadata*>(light->data); level->MaxCLL > 0) {
                peak = level->MaxCLL;
            }
        } else if (const auto* mastering = av_frame_get_side_data(frame, AV_FRAME_DATA_MASTERING_DISPLAY_METADATA)) {
            if (const auto* display = reinterpret_cast<const AVMasteringDisplayMetadata*>(mastering->data); display->has_luminance && av_q2d(display->max_luminance) > 0) {
                peak = av_q2d(display->max_luminance);
            }
        }
        return std::clamp(peak, kReferenceWhiteNits, kMaxPeakNits) / kReferenceWhiteNits;
    }

    bool CoreImageMapper::create_context() {
        if (context_) {
            return true;
        }
        if (![CIFilter filterWithName:@"CIToneMapHeadroom"]) {
            return false;
        }
        CIContext* context = [CIContext contextWithOptions:@{
            kCIContextWorkingFormat: @(kCIFormatRGBAh),
            kCIContextCacheIntermediates: @NO,
        }];
        CGColorSpaceRef color_space = CGColorSpaceCreateWithName(kCGColorSpaceITUR_709);
        if (!context || !color_space) {
            CGColorSpaceRelease(color_space);
            return false;
        }
        context_ = const_cast<void*>(CFRetain((__bridge CFTypeRef) context));
        color_space_ = color_space;
        return true;
    }

    bool CoreImageMapper::configure(const AVFrame* frame, const int width, const int height) {
        const auto* frames = reinterpret_cast<const AVHWFramesContext*>(frame->hw_frames_ctx->data);
        if (frames_ && device_ == frames->device_ref->data && width_ == width && height_ == height) {
            return true;
        }
        reset();
        std::unique_ptr<AVBufferRef, AVBufferDeleter> created(av_hwframe_ctx_alloc(frames->device_ref));
        if (!created) {
            return false;
        }
        auto* output = reinterpret_cast<AVHWFramesContext*>(created->data);
        output->format = AV_PIX_FMT_VIDEOTOOLBOX;
        output->sw_format = AV_PIX_FMT_NV12;
        output->width = width;
        output->height = height;
        if (av_hwframe_ctx_init(created.get()) < 0) {
            return false;
        }
        frames_ = std::move(created);
        device_ = frames->device_ref->data;
        width_ = width;
        height_ = height;
        RTC_LOG(LS_INFO) << "Tone mapping the VideoToolbox frames to " << width << "x" << height << " with Core Image";
        return true;
    }

    bool CoreImageMapper::render(const AVFrame* frame, const AVFrame* output) const {
        CIImage* image = [CIImage imageWithCVPixelBuffer:reinterpret_cast<CVPixelBufferRef>(frame->data[3])];
        CIFilter* filter = [CIFilter filterWithName:@"CIToneMapHeadroom"];
        if (!image || !filter) {
            return false;
        }
        [filter setValue:image forKey:kCIInputImageKey];
        [filter setValue:@(source_headroom(frame)) forKey:@"inputSourceHeadroom"];
        [filter setValue:@1.0 forKey:@"inputTargetHeadroom"];
        CIImage* mapped = filter.outputImage;
        if (!mapped) {
            return false;
        }
        const CGAffineTransform scale = CGAffineTransformMakeScale(
            static_cast<CGFloat>(output->width) / static_cast<CGFloat>(frame->width),
            static_cast<CGFloat>(output->height) / static_cast<CGFloat>(frame->height)
        );
        mapped = [mapped imageByApplyingTransform:scale];
        CIRenderDestination* destination = [[CIRenderDestination alloc] initWithPixelBuffer:reinterpret_cast<CVPixelBufferRef>(output->data[3])];
        destination.colorSpace = static_cast<CGColorSpaceRef>(color_space_);
        NSError* error = nil;
        CIRenderTask* task = [(__bridge CIContext*) context_ startTaskToRender:mapped toDestination:destination error:&error];
#if !__has_feature(objc_arc)
        [destination release];
#endif
        return task && [task waitUntilCompletedAndReturnError:&error];
    }

    void CoreImageMapper::disable() {
        RTC_LOG(LS_WARNING) << "Unable to tone map the VideoToolbox frames with Core Image, falling back to scale_vt";
        unavailable_ = true;
        reset();
    }

    bool CoreImageMapper::map(const AVFrame* frame, const int width, const int height, AVFrame* output) {
        if (unavailable_ || frame->format != AV_PIX_FMT_VIDEOTOOLBOX || !frame->hw_frames_ctx || !frame->data[3] || !ToneMapper::is_hdr(frame)) {
            return false;
        }
        @autoreleasepool {
            if (!create_context() || !configure(frame, width, height) || av_hwframe_get_buffer(frames_.get(), output, 0) < 0 || av_frame_copy_props(output, frame) < 0) {
                av_frame_unref(output);
                disable();
                return false;
            }
            av_frame_remove_side_data(output, AV_FRAME_DATA_MASTERING_DISPLAY_METADATA);
            av_frame_remove_side_data(output, AV_FRAME_DATA_CONTENT_LIGHT_LEVEL);
            ToneMapper::mark_sdr(output);
            if (av_vt_pixbuf_set_attachments(nullptr, reinterpret_cast<CVPixelBufferRef>(output->data[3]), output) < 0 || !render(frame, output)) {
                av_frame_unref(output);
                disable();
                return false;
            }
        }
        return true;
    }

    void CoreImageMapper::reset() {
        frames_.reset();
        device_ = nullptr;
        width_ = 0;
        height_ = 0;
    }
} // ffmpeg
#endif
