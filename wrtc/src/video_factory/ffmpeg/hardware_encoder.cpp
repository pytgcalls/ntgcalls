//
// Created by Lauren on 01/12/26.
//

#ifndef IS_ANDROID
#include <algorithm>
#include <array>
#include <cmath>
#include <mutex>
#include <string_view>
#include <vector>
#include <common_video/h264/h264_common.h>
#include <common_video/h265/h265_common.h>
#include <libyuv/convert.h>
#include <libyuv/convert_from.h>
#include <modules/video_coding/include/video_codec_interface.h>
#include <modules/video_coding/include/video_error_codes.h>
#include <modules/video_coding/svc/create_scalability_structure.h>
#include <rtc_base/buffer.h>
#include <rtc_base/logging.h>
#include <rtc_base/time_utils.h>
#include <wrtc/video_factory/codec_specific.hpp>
#include <wrtc/video_factory/ffmpeg/codec_type.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_device.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_encoder.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_frame_buffer.hpp>

extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/opt.h>
}

constexpr std::array<std::pair<const char*, const char*>, 15> kLowLatencyOptions = {{
    {"preset", "p1"},
    {"tune", "ull"},
    {"zerolatency", "1"},
    {"delay", "0"},
    {"forced-idr", "1"},
    {"rc", "cbr"},
    {"usage", "ultralowlatency"},
    {"quality", "speed"},
    {"header_insertion_mode", "idr"},
    {"forced_idr", "1"},
    {"rc_mode", "CBR"},
    {"realtime", "1"},
    {"allow_sw", "0"},
    {"prio_speed", "1"},
    {"low_power", "0"},
}};

namespace ffmpeg {
    HardwareEncoder::HardwareEncoder(const AVCodec* codec, const webrtc::VideoCodecType codec_type, const std::optional<HardwareAdapter>& adapter): codec_(codec), codec_type_(codec_type), adapter_(adapter), bitstream_parser_(create_bitstream_parser(codec_type)) {}

    HardwareEncoder::~HardwareEncoder() {
        Release();
    }

    const AVCodec* HardwareEncoder::find(const AVCodecID codec_id, const std::optional<HardwareAdapter>& adapter) {
        static std::mutex mutex;
        static std::map<std::pair<AVCodecID, std::optional<HardwareAdapter>>, const AVCodec*> found;
        const std::lock_guard lock(mutex);
        const auto key = std::pair(codec_id, adapter);
        if (const auto it = found.find(key); it != found.end()) {
            return it->second;
        }
        std::vector<const AVCodec*> candidates;
        void* iterator = nullptr;
        while (const AVCodec* codec = av_codec_iterate(&iterator)) {
            if (codec->id == codec_id && av_codec_is_encoder(codec) && codec->capabilities & (AV_CODEC_CAP_HARDWARE | AV_CODEC_CAP_HYBRID) && (!adapter || !HardwareDevice::configs(codec, AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX | AV_CODEC_HW_CONFIG_METHOD_HW_FRAMES_CTX, adapter).empty())) {
                candidates.push_back(codec);
            }
        }
        std::ranges::stable_sort(candidates, {}, [](const AVCodec* codec) {
            return HardwareDevice::priority(codec);
        });
        const AVCodec* result = nullptr;
        for (const AVCodec* codec : candidates) {
            if (probe(codec, adapter)) {
                result = codec;
                break;
            }
        }
        found[key] = result;
        return result;
    }

    bool HardwareEncoder::probe(const AVCodec* codec, const std::optional<HardwareAdapter>& adapter) {
        std::unique_ptr<AVBufferRef, AVBufferDeleter> device;
        return create_context(codec, kProbeWidth, kProbeHeight, kProbeFramerate, kProbeBitrate, 1, device, adapter) != nullptr;
    }

    bool HardwareEncoder::prefers_hardware_frames(const AVCodec* codec) {
        for (const AVCodecHWConfig* config : HardwareDevice::configs(codec, AV_CODEC_HW_CONFIG_METHOD_HW_FRAMES_CTX)) {
            if (HardwareScaler::filter_name(config->device_type)) {
                return true;
            }
        }
        return false;
    }

    std::unique_ptr<AVCodecContext, AVCodecContextDeleter> HardwareEncoder::create_context(const AVCodec* codec, const int width, const int height, const int framerate, const int64_t bitrate, const int async_depth, std::unique_ptr<AVBufferRef, AVBufferDeleter>& device, const std::optional<HardwareAdapter>& adapter) {
        for (const bool hardware_frames : {true, false}) {
            if (hardware_frames && !prefers_hardware_frames(codec)) {
                continue;
            }
            for (const bool high_profile : {true, false}) {
                if (!high_profile && codec->id != AV_CODEC_ID_H264) {
                    continue;
                }
                std::unique_ptr<AVCodecContext, AVCodecContextDeleter> context(avcodec_alloc_context3(codec));
                if (!context) {
                    return nullptr;
                }
                if (open_context(context.get(), codec, width, height, framerate, bitrate, async_depth, device, hardware_frames, adapter, high_profile)) {
                    return context;
                }
                device.reset();
            }
        }
        return nullptr;
    }

    AVPixelFormat HardwareEncoder::software_format(const AVCodec* codec) {
        const AVPixelFormat* formats = nullptr;
        int count = 0;
        if (avcodec_get_supported_config(nullptr, codec, AV_CODEC_CONFIG_PIX_FORMAT, 0, reinterpret_cast<const void**>(&formats), &count) < 0 || !formats) {
            return AV_PIX_FMT_NONE;
        }
        for (int i = 0; i < count; i++) {
            if (formats[i] == AV_PIX_FMT_NV12 || formats[i] == AV_PIX_FMT_YUV420P) {
                return formats[i];
            }
        }
        return AV_PIX_FMT_NONE;
    }

    bool HardwareEncoder::attach_hardware_frames(AVCodecContext* context, const AVCodec* codec, std::unique_ptr<AVBufferRef, AVBufferDeleter>& device, const std::optional<HardwareAdapter>& adapter) {
        for (const AVCodecHWConfig* config : HardwareDevice::configs(codec, AV_CODEC_HW_CONFIG_METHOD_HW_FRAMES_CTX, adapter)) {
            AVBufferRef* device_ref = nullptr;
            if (HardwareDevice::create(&device_ref, config->device_type, adapter) < 0) {
                continue;
            }
            device.reset(device_ref);
            std::unique_ptr<AVBufferRef, AVBufferDeleter> frames(av_hwframe_ctx_alloc(device.get()));
            if (!frames) {
                return false;
            }
            auto* frames_context = reinterpret_cast<AVHWFramesContext*>(frames->data);
            frames_context->format = config->pix_fmt;
            frames_context->sw_format = AV_PIX_FMT_NV12;
            frames_context->width = context->width;
            frames_context->height = context->height;
            frames_context->initial_pool_size = kHardwarePoolSize;
            if (av_hwframe_ctx_init(frames.get()) < 0) {
                device.reset();
                continue;
            }
            context->pix_fmt = config->pix_fmt;
            context->hw_frames_ctx = av_buffer_ref(frames.get());
            return context->hw_frames_ctx != nullptr;
        }
        return false;
    }

    void HardwareEncoder::set_low_latency_options(const AVCodecContext* context, const int async_depth) {
        for (const auto& [key, value] : kLowLatencyOptions) {
            av_opt_set(context->priv_data, key, value, 0);
        }
        av_opt_set_int(context->priv_data, "async_depth", async_depth, 0);
    }

    void HardwareEncoder::set_profile(AVCodecContext* context, const bool high_profile) {
        if (context->codec_id != AV_CODEC_ID_H264) {
            return;
        }
        if (high_profile) {
            context->profile = AV_PROFILE_H264_HIGH;
            av_opt_set(context->priv_data, "profile", "high", 0);
            return;
        }
        context->profile = AV_PROFILE_H264_CONSTRAINED_BASELINE;
        if (av_opt_set(context->priv_data, "profile", "constrained_baseline", 0) < 0) {
            av_opt_set(context->priv_data, "profile", "baseline", 0);
        }
    }

    bool HardwareEncoder::open_context(AVCodecContext* context, const AVCodec* codec, const int width, const int height, const int framerate, const int64_t bitrate, const int async_depth, std::unique_ptr<AVBufferRef, AVBufferDeleter>& device, const bool hardware_frames, const std::optional<HardwareAdapter>& adapter, const bool high_profile) {
        context->width = width;
        context->height = height;
        context->time_base = {.num = 1, .den = framerate};
        context->framerate = {.num = framerate, .den = 1};
        context->gop_size = kKeyFrameInterval;
        context->max_b_frames = 0;
        context->bit_rate = bitrate;
        context->rc_max_rate = bitrate;
        context->rc_buffer_size = static_cast<int>(bitrate);
        if (hardware_frames) {
            if (!attach_hardware_frames(context, codec, device, adapter)) {
                return false;
            }
        } else if (const AVPixelFormat format = software_format(codec); format != AV_PIX_FMT_NONE) {
            context->pix_fmt = format;
        } else if (!attach_hardware_frames(context, codec, device, adapter)) {
            return false;
        }
        set_low_latency_options(context, async_depth);
        set_profile(context, high_profile);
        return avcodec_open2(context, codec, nullptr) >= 0;
    }

    int32_t HardwareEncoder::open(const int width, const int height) {
        opened_bitrate_ = bitrate_;
        opened_framerate_ = effective_framerate();
        opened_async_depth_ = async_depth_;
        context_ = create_context(codec_, width, height, opened_framerate_, bitrate_, async_depth_, device_, adapter_);
        if (!context_) {
            RTC_LOG(LS_ERROR) << "Unable to open " << codec_->name << " at " << width << "x" << height;
            context_.reset();
            device_.reset();
            return WEBRTC_VIDEO_CODEC_ERROR;
        }
        frame_.reset(av_frame_alloc());
        packet_.reset(av_packet_alloc());
        if (!frame_ || !packet_) {
            return WEBRTC_VIDEO_CODEC_MEMORY;
        }
        frame_->format = context_->hw_frames_ctx ? AV_PIX_FMT_NV12 : context_->pix_fmt;
        frame_->width = width;
        frame_->height = height;
        if (av_frame_get_buffer(frame_.get(), 0) < 0) {
            return WEBRTC_VIDEO_CODEC_MEMORY;
        }
        return WEBRTC_VIDEO_CODEC_OK;
    }

    int32_t HardwareEncoder::InitEncode(const webrtc::VideoCodec* codec_settings, const Settings&) {
        if (!codec_ || !codec_settings || codec_settings->codecType != codec_type_ || codec_settings->width < 1 || codec_settings->height < 1 || codec_settings->maxFramerate == 0) {
            return WEBRTC_VIDEO_CODEC_ERR_PARAMETER;
        }
        Release();
        if (codec_type_ == webrtc::kVideoCodecAV1) {
            if (codec_settings->GetScalabilityMode().value_or(webrtc::ScalabilityMode::kL1T1) != webrtc::ScalabilityMode::kL1T1) {
                return WEBRTC_VIDEO_CODEC_ERR_PARAMETER;
            }
            svc_controller_ = webrtc::CreateScalabilityStructure(webrtc::ScalabilityMode::kL1T1);
        }
        framerate_ = static_cast<int>(codec_settings->maxFramerate);
        bitrate_ = static_cast<int64_t>(codec_settings->startBitrate) * 1000;
        const int32_t result = open(aligned(codec_settings->width), aligned(codec_settings->height));
        if (result == WEBRTC_VIDEO_CODEC_OK) {
            RTC_LOG(LS_INFO) << "Hardware encoding " << avcodec_get_name(codec_->id) << " with " << codec_->name << (adapter_ ? " on " + adapter_->id() : "");
        }
        return result;
    }

    int32_t HardwareEncoder::RegisterEncodeCompleteCallback(webrtc::EncodedImageCallback* callback) {
        callback_ = callback;
        return WEBRTC_VIDEO_CODEC_OK;
    }

    int32_t HardwareEncoder::Release() {
        context_.reset();
        scaler_.reset();
        device_.reset();
        HardwareDevice::collect();
        frame_.reset();
        packet_.reset();
        pending_frames_.clear();
        layer_configs_.clear();
        svc_controller_.reset();
        measured_framerate_ = 0;
        window_start_us_ = -1;
        last_frame_us_ = -1;
        window_encode_us_ = 0;
        async_depth_ = 1;
        last_reopen_us_ = -1;
        return WEBRTC_VIDEO_CODEC_OK;
    }

    bool HardwareEncoder::follows_bitrate(const AVCodec* codec) {
        const std::string_view name = codec->name;
        return name.ends_with("_nvenc") || name.ends_with("_qsv");
    }

    bool HardwareEncoder::drains_on_reopen(const AVCodec* codec) {
        return std::string_view(codec->name).ends_with("_videotoolbox");
    }

    bool HardwareEncoder::needs_reopen(const int width, const int height) const {
        if (width != context_->width || height != context_->height || async_depth_ != opened_async_depth_) {
            return true;
        }
        const bool drains = drains_on_reopen(codec_);
        const bool ramping_up = drains && bitrate_ > opened_bitrate_;
        const bool severe_drop = drains && bitrate_ > 0 && static_cast<double>(bitrate_) < static_cast<double>(opened_bitrate_) / kSevereDropRatio;
        const int64_t now = webrtc::TimeMicros();
        if (const auto cooldown = ramping_up ? kDrainingRampCooldownUs : kReopenCooldownUs; !severe_drop && last_reopen_us_ >= 0 && now - last_reopen_us_ < cooldown) {
            return false;
        }
        if (opened_framerate_ > 0 && outside_ratio(effective_framerate(), opened_framerate_, drains ? kDrainingFramerateRatio : kReopenBitrateRatio)) {
            return true;
        }
        if (follows_bitrate(codec_) || opened_bitrate_ <= 0 || (drains && std::max(bitrate_, opened_bitrate_) <= kDrainingMinBitrate)) {
            return false;
        }
        const bool settled = last_reopen_us_ < 0 || now - last_reopen_us_ >= kDrainingSettledUs;
        return outside_ratio(static_cast<double>(bitrate_), static_cast<double>(opened_bitrate_), ramping_up && !settled ? kDrainingRampRatio : kReopenBitrateRatio);
    }

    bool HardwareEncoder::outside_ratio(const double value, const double reference, const double ratio) {
        return value > reference * ratio || value < reference / ratio;
    }

    void HardwareEncoder::measure_framerate(const int64_t encode_us) {
        const int64_t now = webrtc::TimeMicros();
        if (drains_on_reopen(codec_) && last_frame_us_ >= 0 && now - last_frame_us_ > kFramerateGapUs) {
            window_start_us_ = -1;
            measured_framerate_ = 0;
        }
        last_frame_us_ = now;
        if (window_start_us_ < 0) {
            window_start_us_ = now;
            window_frames_ = 0;
            window_encode_us_ = 0;
        }
        window_frames_++;
        window_encode_us_ += encode_us;
        if (const int64_t elapsed = now - window_start_us_; elapsed >= kFramerateWindowUs) {
            measured_framerate_ = static_cast<int>(std::lround(static_cast<double>(window_frames_) * 1000000 / static_cast<double>(elapsed)));
            if (async_depth_ < kPipelinedAsyncDepth && framerate_ > 0 && static_cast<double>(window_encode_us_) / window_frames_ > kBusyEncodeRatio * 1000000 / framerate_) {
                async_depth_ = kPipelinedAsyncDepth;
                RTC_LOG(LS_INFO) << codec_->name << " is slower than " << framerate_ << " fps, encoding " << async_depth_ << " frames at once";
            }
            window_start_us_ = now;
            window_frames_ = 0;
            window_encode_us_ = 0;
        }
    }

    int HardwareEncoder::effective_framerate() const {
        if (drains_on_reopen(codec_) && measured_framerate_ <= 0 && last_frame_us_ >= 0 && opened_framerate_ > 0) {
            return opened_framerate_;
        }
        if (measured_framerate_ <= 0 || framerate_ <= 0) {
            return framerate_;
        }
        return std::min(measured_framerate_, framerate_);
    }

    int HardwareEncoder::aligned(const int size) {
        return size / kResolutionAlignment * kResolutionAlignment;
    }

    bool HardwareEncoder::fill_frame(const webrtc::VideoFrame& frame) const {
        const webrtc::scoped_refptr<webrtc::I420BufferInterface> buffer = frame.video_frame_buffer()->ToI420();
        if (!buffer || av_frame_make_writable(frame_.get()) < 0) {
            return false;
        }
        const int x = (buffer->width() - frame_->width) / 4 * 2;
        const int y = (buffer->height() - frame_->height) / 4 * 2;
        const uint8_t* source_y = buffer->DataY() + y * buffer->StrideY() + x;
        const uint8_t* source_u = buffer->DataU() + y / 2 * buffer->StrideU() + x / 2;
        const uint8_t* source_v = buffer->DataV() + y / 2 * buffer->StrideV() + x / 2;
        if (frame_->format == AV_PIX_FMT_NV12) {
            return libyuv::I420ToNV12(
                source_y, buffer->StrideY(),
                source_u, buffer->StrideU(),
                source_v, buffer->StrideV(),
                frame_->data[0], frame_->linesize[0],
                frame_->data[1], frame_->linesize[1],
                frame_->width, frame_->height
            ) == 0;
        }
        return libyuv::I420Copy(
            source_y, buffer->StrideY(),
            source_u, buffer->StrideU(),
            source_v, buffer->StrideV(),
            frame_->data[0], frame_->linesize[0],
            frame_->data[1], frame_->linesize[1],
            frame_->data[2], frame_->linesize[2],
            frame_->width, frame_->height
        ) == 0;
    }

    std::unique_ptr<AVFrame, AVFrameDeleter> HardwareEncoder::gpu_frame(const webrtc::VideoFrame& frame) {
        if (!gpu_input_ || !context_->hw_frames_ctx || !device_) {
            return nullptr;
        }
        const auto* buffer = dynamic_cast<const HardwareFrameBuffer*>(frame.video_frame_buffer().get());
        if (!buffer) {
            return nullptr;
        }
        const AVFrame* source = buffer->frame();
        if (!buffer->converts_on_gpu() || !source->hw_frames_ctx || reinterpret_cast<const AVHWFramesContext*>(source->hw_frames_ctx->data)->device_ref->data != device_->data) {
            return nullptr;
        }
        std::unique_ptr<AVFrame, AVFrameDeleter> output(av_frame_alloc());
        if (!output) {
            return nullptr;
        }
        if (buffer->scaled(context_->width, context_->height, output.get()) && output->hw_frames_ctx && reinterpret_cast<const AVHWFramesContext*>(output->hw_frames_ctx->data)->sw_format == AV_PIX_FMT_NV12) {
            return output;
        }
        if (!scaler_.scale(source, context_->width, context_->height, AV_PIX_FMT_NV12, output.get())) {
            gpu_input_ = false;
            scaler_.reset();
            return nullptr;
        }
        return output;
    }

    std::unique_ptr<AVFrame, AVFrameDeleter> HardwareEncoder::cpu_frame(const webrtc::VideoFrame& frame) const {
        if (!fill_frame(frame)) {
            return nullptr;
        }
        std::unique_ptr<AVFrame, AVFrameDeleter> output(av_frame_alloc());
        if (!output) {
            return nullptr;
        }
        if (!context_->hw_frames_ctx) {
            return av_frame_ref(output.get(), frame_.get()) < 0 ? nullptr : std::move(output);
        }
        if (av_hwframe_get_buffer(context_->hw_frames_ctx, output.get(), 0) < 0 || av_hwframe_transfer_data(output.get(), frame_.get(), 0) < 0) {
            return nullptr;
        }
        return output;
    }

    int HardwareEncoder::submit(AVFrame* input, const int64_t pts, const bool key_frame) const {
        input->pts = pts;
        input->pict_type = key_frame ? AV_PICTURE_TYPE_I : AV_PICTURE_TYPE_NONE;
        if (key_frame) {
            input->flags |= AV_FRAME_FLAG_KEY;
        } else {
            input->flags &= ~AV_FRAME_FLAG_KEY;
        }
        return avcodec_send_frame(context_.get(), input);
    }

    int32_t HardwareEncoder::send_frame(const webrtc::VideoFrame& frame, bool key_frame) {
        auto input = gpu_frame(frame);
        const bool on_gpu = input != nullptr;
        if (!input) {
            input = cpu_frame(frame);
        }
        if (!input) {
            return WEBRTC_VIDEO_CODEC_ERROR;
        }
        const int64_t pts = next_pts_++;
        if (svc_controller_) {
            const auto layer_config = svc_controller_->NextFrameConfig(key_frame).front();
            key_frame = layer_config.IsKeyframe();
            layer_configs_.emplace(pts, layer_config);
        }
        pending_frames_.emplace(pts, frame);
        int result = submit(input.get(), pts, key_frame);
        if (result < 0 && on_gpu) {
            RTC_LOG(LS_WARNING) << codec_->name << " does not accept the scaled hardware frames, uploading them from memory";
            gpu_input_ = false;
            scaler_.reset();
            input = cpu_frame(frame);
            result = input ? submit(input.get(), pts, key_frame) : AVERROR(ENOMEM);
        }
        if (result < 0) {
            pending_frames_.erase(pts);
            layer_configs_.erase(pts);
            return WEBRTC_VIDEO_CODEC_ERROR;
        }
        return WEBRTC_VIDEO_CODEC_OK;
    }

    bool HardwareEncoder::is_filler(const uint8_t header) const {
        if (codec_type_ == webrtc::kVideoCodecH265) {
            return static_cast<uint8_t>(webrtc::H265::ParseNaluType(header)) == kH265FillerType;
        }
        return webrtc::H264::ParseNaluType(header) == webrtc::H264::NaluType::kFiller;
    }

    webrtc::scoped_refptr<webrtc::EncodedImageBuffer> HardwareEncoder::without_filler(const std::span<const uint8_t> data) const {
        if (codec_type_ != webrtc::kVideoCodecH264 && codec_type_ != webrtc::kVideoCodecH265) {
            return webrtc::EncodedImageBuffer::Create(data.data(), data.size());
        }
        auto output = webrtc::Buffer::CreateWithCapacity(data.size());
        for (const auto& [start_offset, payload_start_offset, payload_size] : webrtc::H264::FindNaluIndices(data)) {
            if (payload_size == 0 || is_filler(data[payload_start_offset])) {
                continue;
            }
            output.AppendData(data.subspan(start_offset, payload_start_offset + payload_size - start_offset));
        }
        return webrtc::EncodedImageBuffer::Create(std::move(output));
    }

    int32_t HardwareEncoder::receive_packets() {
        while (true) {
            const int result = avcodec_receive_packet(context_.get(), packet_.get());
            if (result == AVERROR(EAGAIN) || result == AVERROR_EOF) {
                return WEBRTC_VIDEO_CODEC_OK;
            }
            if (result < 0) {
                return WEBRTC_VIDEO_CODEC_ERROR;
            }
            const int64_t packet_pts = packet_->pts;
            const auto pending = pending_frames_.find(packet_pts);
            if (pending == pending_frames_.end()) {
                av_packet_unref(packet_.get());
                continue;
            }
            const webrtc::VideoFrame source = pending->second;
            pending_frames_.erase(pending_frames_.begin(), std::next(pending));
            encoded_image_.SetEncodedData(without_filler(std::span<const uint8_t>(packet_->data, packet_->size)));
            encoded_image_._encodedWidth = context_->width;
            encoded_image_._encodedHeight = context_->height;
            encoded_image_.SetRtpTimestamp(source.rtp_timestamp());
            encoded_image_.capture_time_ms_ = source.render_time_ms();
            encoded_image_.rotation_ = source.rotation();
            encoded_image_.SetColorSpace(source.color_space());
            encoded_image_._frameType = packet_->flags & AV_PKT_FLAG_KEY ? webrtc::VideoFrameType::kVideoFrameKey : webrtc::VideoFrameType::kVideoFrameDelta;
            encoded_image_.qp_ = -1;
            if (bitstream_parser_) {
                bitstream_parser_->ParseBitstream(encoded_image_);
                encoded_image_.qp_ = bitstream_parser_->GetLastSliceQp().value_or(-1);
            }
            av_packet_unref(packet_.get());
            auto codec_specific = wrtc::video_factory::CodecSpecific::info(codec_type_, encoded_image_._frameType == webrtc::VideoFrameType::kVideoFrameKey, static_cast<uint16_t>(context_->width), static_cast<uint16_t>(context_->height));
            if (const auto layer_config = layer_configs_.find(packet_pts); svc_controller_ && layer_config != layer_configs_.end()) {
                codec_specific.generic_frame_info = svc_controller_->OnEncodeDone(layer_config->second);
                if (encoded_image_._frameType == webrtc::VideoFrameType::kVideoFrameKey) {
                    codec_specific.template_structure = svc_controller_->DependencyStructure();
                }
                codec_specific.scalability_mode = webrtc::ScalabilityMode::kL1T1;
                layer_configs_.erase(layer_configs_.begin(), std::next(layer_config));
            }
            callback_->OnEncodedImage(encoded_image_, &codec_specific);
        }
    }

    int32_t HardwareEncoder::Encode(const webrtc::VideoFrame& frame, const std::vector<webrtc::VideoFrameType>* frame_types) {
        if (!context_) {
            return WEBRTC_VIDEO_CODEC_UNINITIALIZED;
        }
        if (!callback_) {
            return WEBRTC_VIDEO_CODEC_UNINITIALIZED;
        }
        if (bitrate_ == 0) {
            return WEBRTC_VIDEO_CODEC_OK;
        }
        bool key_frame = false;
        if (frame_types) {
            key_frame = std::ranges::find(*frame_types, webrtc::VideoFrameType::kVideoFrameKey) != frame_types->end();
        }
        if (needs_reopen(aligned(frame.width()), aligned(frame.height()))) {
            if (open(aligned(frame.width()), aligned(frame.height())) != WEBRTC_VIDEO_CODEC_OK) {
                return fall_back_to_software();
            }
            last_reopen_us_ = webrtc::TimeMicros();
            key_frame = true;
        }
        const int64_t started_us = webrtc::TimeMicros();
        if (send_frame(frame, key_frame) != WEBRTC_VIDEO_CODEC_OK || receive_packets() != WEBRTC_VIDEO_CODEC_OK) {
            return fall_back_to_software();
        }
        measure_framerate(webrtc::TimeMicros() - started_us);
        return WEBRTC_VIDEO_CODEC_OK;
    }

    int32_t HardwareEncoder::fall_back_to_software() const {
        RTC_LOG(LS_WARNING) << "Hardware encoder " << codec_->name << " failed, encoding in software";
        return WEBRTC_VIDEO_CODEC_FALLBACK_SOFTWARE;
    }

    void HardwareEncoder::SetRates(const RateControlParameters& parameters) {
        bitrate_ = parameters.bitrate.get_sum_bps();
        if (parameters.framerate_fps > 0) {
            framerate_ = static_cast<int>(std::lround(parameters.framerate_fps));
        }
        if (!context_ || bitrate_ == 0) {
            return;
        }
        context_->bit_rate = bitrate_;
        context_->rc_max_rate = bitrate_;
        context_->rc_buffer_size = static_cast<int>(bitrate_);
    }

    webrtc::VideoEncoder::EncoderInfo HardwareEncoder::GetEncoderInfo() const {
        EncoderInfo info;
        info.supports_native_handle = gpu_input_ && context_ && context_->hw_frames_ctx;
        info.implementation_name = std::string("FFmpeg ") + (codec_ ? codec_->name : "none");
        info.scaling_settings = bitstream_parser_ ? ScalingSettings(kLowQpThreshold, kHighQpThreshold) : ScalingSettings(ScalingSettings::kOff);
        info.is_hardware_accelerated = true;
        info.supports_simulcast = false;
        info.requested_resolution_alignment = kResolutionAlignment;
        info.apply_alignment_to_all_simulcast_layers = true;
        info.preferred_pixel_formats = {webrtc::VideoFrameBuffer::Type::kI420};
        return info;
    }
} // ffmpeg
#endif
