//
// Created by Lauren on 05/11/24.
//

#ifndef IS_ANDROID
// ReSharper disable CppDFAUnusedValue
#include <algorithm>
#include <limits>
#include <map>
#include <mutex>
#include <string>
#include <vector>
#include <api/video_codecs/video_codec.h>
#include <common_video/include/video_frame_buffer.h>
#include <modules/video_coding/include/video_error_codes.h>
#include <rtc_base/logging.h>
#include <system_wrappers/include/metrics.h>
#include <wrtc/video_factory/ffmpeg/av_decoder.hpp>
#include <wrtc/video_factory/ffmpeg/av_packet_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/codec_type.hpp>
#include <wrtc/video_factory/ffmpeg/color_space.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_device.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_frame_buffer.hpp>
#include <wrtc/video_factory/ffmpeg/hdr_frame_buffer.hpp>

extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
}

// Currently updated with the latest commit from:
// https://webrtc.googlesource.com/src/+/8037fc6ffa131805248c2a63c3edec69155b05cf

constexpr std::array kPixelFormatsSupported = {
    AV_PIX_FMT_YUV420P, AV_PIX_FMT_YUV422P, AV_PIX_FMT_YUV444P,
    AV_PIX_FMT_YUVJ420P, AV_PIX_FMT_YUVJ422P, AV_PIX_FMT_YUVJ444P,
    AV_PIX_FMT_YUV420P10LE, AV_PIX_FMT_YUV422P10LE, AV_PIX_FMT_YUV444P10LE
};

constexpr size_t kYPlaneIndex = 0;
constexpr size_t kUPlaneIndex = 1;
constexpr size_t kVPlaneIndex = 2;

namespace ffmpeg {
    AvDecoder::AvDecoder(const webrtc::VideoCodecType codec_type, const wrtc::models::VideoAcceleration& acceleration, const bool hardware_only): codec_type_(codec_type),
                                bitstream_parser_(create_bitstream_parser(codec_type)),
                                ffmpeg_buffer_pool_(true),
                                hdr_(acceleration.hdr),
                                adapter_(HardwareAdapter::parse(acceleration.decoder)),
                                downloader_(std::make_shared<HardwareDownloader>(acceleration.hdr)),
                                decoded_image_callback_(nullptr),
                                has_reported_init_(false),
                                has_reported_error_(false),
                                hardware_only_(hardware_only),
                                software_only_(acceleration.software_decoding()) {}

    AvDecoder::~AvDecoder() {
        Release();
    }

    bool AvDecoder::Configure(const Settings& settings) {
        report_init();
        if (settings.codec_type() != codec_type_) {
            report_error();
            return false;
        }
        if (const int32_t ret = Release(); ret != WEBRTC_VIDEO_CODEC_OK) {
            report_error();
            return false;
        }
        settings_ = settings;
        RTC_DCHECK(!av_context_);
        const auto codecs = candidates(codec_id(codec_type_), adapter_);
        if (std::ranges::none_of(codecs, [this, &settings](const AVCodec* codec) { return open(settings, codec); })) {
            if (codecs.empty()) {
                RTC_LOG(LS_ERROR) << "FFmpeg decoder not found for " << webrtc::CodecTypeToPayloadString(codec_type_);
            }
            Release();
            report_error();
            return false;
        }

        av_frame_.reset(av_frame_alloc());

        if (const std::optional<int> buffer_pool_size = settings.buffer_pool_size()) {
            if (!ffmpeg_buffer_pool_.Resize(*buffer_pool_size)) {
                return false;
            }
        }
        return true;
    }

    std::vector<const AVCodec*> AvDecoder::candidates(const AVCodecID id, const std::optional<HardwareAdapter>& adapter) {
        std::vector<const AVCodec*> codecs;
        for (const AVCodec* codec : {avcodec_find_decoder_by_name((std::string(avcodec_get_name(id)) + "_amf").c_str()), avcodec_find_decoder(id)}) {
            if (codec) {
                codecs.push_back(codec);
            }
        }
        std::ranges::stable_sort(codecs, {}, [&adapter](const AVCodec* codec) {
            return std::pair(adapter && HardwareDevice::configs(codec, AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX, adapter).empty(), HardwareDevice::priority(codec));
        });
        return codecs;
    }

    bool AvDecoder::hardware_available(const AVCodecID id) {
        return hardware_device(id).has_value();
    }

    std::optional<AVHWDeviceType> AvDecoder::hardware_device(const AVCodecID id) {
        static std::mutex mutex;
        static std::map<AVCodecID, std::optional<AVHWDeviceType>> found;
        const std::lock_guard lock(mutex);
        if (const auto it = found.find(id); it != found.end()) {
            return it->second;
        }
        std::optional<AVHWDeviceType> result;
        const auto codecs = candidates(id, std::nullopt);
        if (const auto it = std::ranges::find_if(codecs, HardwareDevice::usable); it != codecs.end()) {
            result = HardwareDevice::configs(*it, AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX | AV_CODEC_HW_CONFIG_METHOD_HW_FRAMES_CTX).front()->device_type;
        }
        return found[id] = result;
    }

    bool AvDecoder::supports(const AVCodecID id, const HardwareAdapter& adapter) {
        return std::ranges::any_of(candidates(id, adapter), [&adapter](const AVCodec* codec) {
            return !HardwareDevice::configs(codec, AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX, adapter).empty();
        });
    }

    bool AvDecoder::open(const Settings& settings, const AVCodec* codec) {
        av_context_.reset(avcodec_alloc_context3(nullptr));
        av_context_->codec_type = AVMEDIA_TYPE_VIDEO;
        av_context_->codec_id = codec->id;
        if (const webrtc::RenderResolution& resolution = settings.max_render_resolution(); resolution.Valid()) {
            av_context_->coded_width = resolution.Width();
            av_context_->coded_height = resolution.Height();
        }
        av_context_->extradata = nullptr;
        av_context_->extradata_size = 0;
        av_context_->thread_count = std::max(settings.number_of_cores(), 1);
        av_context_->thread_type = FF_THREAD_SLICE;
        av_context_->get_buffer2 = av_get_buffer2;
        av_context_->opaque = this;
        hardware_format_ = AV_PIX_FMT_NONE;
        hardware_lost_ = false;
        if (!software_only_) {
            attach_hardware_device(codec);
        }
        if ((hardware_only_ || codec->capabilities & AV_CODEC_CAP_HARDWARE) && !av_context_->hw_device_ctx) {
            av_context_.reset();
            return false;
        }
        if (const int res = avcodec_open2(av_context_.get(), codec, nullptr); res < 0) {
            RTC_LOG(LS_ERROR) << "avcodec_open2 error for " << codec->name << ": " << res;
            av_context_.reset();
            hardware_format_ = AV_PIX_FMT_NONE;
            return false;
        }
        return true;
    }

    int32_t AvDecoder::RegisterDecodeCompleteCallback(webrtc::DecodedImageCallback* callback) {
        decoded_image_callback_ = callback;
        return WEBRTC_VIDEO_CODEC_OK;
    }

    int32_t AvDecoder::Release() {
        av_context_.reset();
        av_frame_.reset();
        timestamps_.clear();
        HardwareDevice::collect();
        hardware_format_ = AV_PIX_FMT_NONE;
        return WEBRTC_VIDEO_CODEC_OK;
    }

    void AvDecoder::report_init() {
        if (has_reported_init_)
            return;
        RTC_HISTOGRAM_ENUMERATION("WebRTC.Video.FFmpegDecoder.Event", DecoderEventInit, DecoderEventMax);
        has_reported_init_ = true;
    }

    void AvDecoder::report_error() {
        if (has_reported_error_)
            return;
        RTC_HISTOGRAM_ENUMERATION("WebRTC.Video.FFmpegDecoder.Event", DecoderEventError, DecoderEventMax);
        has_reported_error_ = true;
    }

    int AvDecoder::av_get_buffer2(AVCodecContext* context, AVFrame* av_frame, const int flags) {
        auto* decoder = static_cast<AvDecoder*>(context->opaque);
        RTC_DCHECK(decoder);
        if (context->pix_fmt == decoder->hardware_format_) {
            return avcodec_default_get_buffer2(context, av_frame, flags);
        }
        RTC_DCHECK(context->codec->capabilities | AV_CODEC_CAP_DR1);

        const auto pixel_format_supported = std::ranges::find_if(kPixelFormatsSupported, [context](const AVPixelFormat format) {
            return context->pix_fmt == format;
        });

        if (pixel_format_supported == kPixelFormatsSupported.end()) {
            RTC_LOG(LS_ERROR) << "Unsupported pixel format: " << context->pix_fmt;
            decoder->report_error();
            return -1;
        }

        int width = av_frame->width;
        int height = av_frame->height;

        RTC_CHECK_EQ(context->lowres, 0);

        avcodec_align_dimensions(context, &width, &height);

        RTC_CHECK_GE(width, 0);
        RTC_CHECK_GE(height, 0);
        if (const int ret = av_image_check_size(static_cast<unsigned int>(width), static_cast<unsigned int>(height), 0, nullptr); ret < 0) {
            RTC_LOG(LS_ERROR) << "Invalid picture size " << width << "x" << height;
            decoder->report_error();
            return ret;
        }

        webrtc::scoped_refptr<webrtc::PlanarYuvBuffer> frame_buffer;
        webrtc::scoped_refptr<webrtc::I444Buffer> i444_buffer;
        webrtc::scoped_refptr<webrtc::I420Buffer> i420_buffer;
        webrtc::scoped_refptr<webrtc::I422Buffer> i422_buffer;
        webrtc::scoped_refptr<webrtc::I010Buffer> i010_buffer;
        webrtc::scoped_refptr<webrtc::I210Buffer> i210_buffer;
        webrtc::scoped_refptr<webrtc::I410Buffer> i410_buffer;
        int bytes_per_pixel = 1;
        switch (context->pix_fmt) {
        case AV_PIX_FMT_YUV420P:
        case AV_PIX_FMT_YUVJ420P:
            i420_buffer = decoder->ffmpeg_buffer_pool_.CreateI420Buffer(width, height);
            av_frame->data[kYPlaneIndex] = i420_buffer->MutableDataY();
            av_frame->linesize[kYPlaneIndex] = i420_buffer->StrideY();
            av_frame->data[kUPlaneIndex] = i420_buffer->MutableDataU();
            av_frame->linesize[kUPlaneIndex] = i420_buffer->StrideU();
            av_frame->data[kVPlaneIndex] = i420_buffer->MutableDataV();
            av_frame->linesize[kVPlaneIndex] = i420_buffer->StrideV();
            RTC_DCHECK_EQ(av_frame->extended_data, av_frame->data);
            frame_buffer = i420_buffer;
            break;
        case AV_PIX_FMT_YUV444P:
        case AV_PIX_FMT_YUVJ444P:
            i444_buffer = decoder->ffmpeg_buffer_pool_.CreateI444Buffer(width, height);
            av_frame->data[kYPlaneIndex] = i444_buffer->MutableDataY();
            av_frame->linesize[kYPlaneIndex] = i444_buffer->StrideY();
            av_frame->data[kUPlaneIndex] = i444_buffer->MutableDataU();
            av_frame->linesize[kUPlaneIndex] = i444_buffer->StrideU();
            av_frame->data[kVPlaneIndex] = i444_buffer->MutableDataV();
            av_frame->linesize[kVPlaneIndex] = i444_buffer->StrideV();
            frame_buffer = i444_buffer;
            break;
        case AV_PIX_FMT_YUV422P:
        case AV_PIX_FMT_YUVJ422P:
            i422_buffer = decoder->ffmpeg_buffer_pool_.CreateI422Buffer(width, height);
            av_frame->data[kYPlaneIndex] = i422_buffer->MutableDataY();
            av_frame->linesize[kYPlaneIndex] = i422_buffer->StrideY();
            av_frame->data[kUPlaneIndex] = i422_buffer->MutableDataU();
            av_frame->linesize[kUPlaneIndex] = i422_buffer->StrideU();
            av_frame->data[kVPlaneIndex] = i422_buffer->MutableDataV();
            av_frame->linesize[kVPlaneIndex] = i422_buffer->StrideV();
            frame_buffer = i422_buffer;
            break;
        case AV_PIX_FMT_YUV420P10LE:
            i010_buffer = decoder->ffmpeg_buffer_pool_.CreateI010Buffer(width, height);
            av_frame->data[kYPlaneIndex] = reinterpret_cast<bytes::byte*>(i010_buffer->MutableDataY());
            av_frame->linesize[kYPlaneIndex] = i010_buffer->StrideY() * 2;
            av_frame->data[kUPlaneIndex] = reinterpret_cast<bytes::byte*>(i010_buffer->MutableDataU());
            av_frame->linesize[kUPlaneIndex] = i010_buffer->StrideU() * 2;
            av_frame->data[kVPlaneIndex] = reinterpret_cast<bytes::byte*>(i010_buffer->MutableDataV());
            av_frame->linesize[kVPlaneIndex] = i010_buffer->StrideV() * 2;
            frame_buffer = i010_buffer;
            bytes_per_pixel = 2;
            break;
        case AV_PIX_FMT_YUV422P10LE:
            i210_buffer = decoder->ffmpeg_buffer_pool_.CreateI210Buffer(width, height);
            av_frame->data[kYPlaneIndex] = reinterpret_cast<bytes::byte*>(i210_buffer->MutableDataY());
            av_frame->linesize[kYPlaneIndex] = i210_buffer->StrideY() * 2;
            av_frame->data[kUPlaneIndex] = reinterpret_cast<bytes::byte*>(i210_buffer->MutableDataU());
            av_frame->linesize[kUPlaneIndex] = i210_buffer->StrideU() * 2;
            av_frame->data[kVPlaneIndex] = reinterpret_cast<bytes::byte*>(i210_buffer->MutableDataV());
            av_frame->linesize[kVPlaneIndex] = i210_buffer->StrideV() * 2;
            frame_buffer = i210_buffer;
            bytes_per_pixel = 2;
            break;
        case AV_PIX_FMT_YUV444P10LE:
            i410_buffer = decoder->ffmpeg_buffer_pool_.CreateI410Buffer(width, height);
            av_frame->data[kYPlaneIndex] = reinterpret_cast<bytes::byte*>(i410_buffer->MutableDataY());
            av_frame->linesize[kYPlaneIndex] = i410_buffer->StrideY() * 2;
            av_frame->data[kUPlaneIndex] = reinterpret_cast<bytes::byte*>(i410_buffer->MutableDataU());
            av_frame->linesize[kUPlaneIndex] = i410_buffer->StrideU() * 2;
            av_frame->data[kVPlaneIndex] = reinterpret_cast<bytes::byte*>(i410_buffer->MutableDataV());
            av_frame->linesize[kVPlaneIndex] = i410_buffer->StrideV() * 2;
            frame_buffer = i410_buffer;
            bytes_per_pixel = 2;
            break;
        default:
            RTC_LOG(LS_ERROR) << "Unsupported buffer type " << context->pix_fmt
                              << ". Check supported supported pixel formats!";
            decoder->report_error();
            return -1;
        }

        const int y_size = width * height * bytes_per_pixel;
        const int uv_size = frame_buffer->ChromaWidth() * frame_buffer->ChromaHeight() * bytes_per_pixel;
        RTC_DCHECK_EQ(av_frame->data[kUPlaneIndex], av_frame->data[kYPlaneIndex] + y_size);
        RTC_DCHECK_EQ(av_frame->data[kVPlaneIndex], av_frame->data[kUPlaneIndex] + uv_size);
        const int total_size = y_size + 2 * uv_size;

        av_frame->format = context->pix_fmt;
        av_frame->buf[0] = av_buffer_create(
            av_frame->data[kYPlaneIndex], total_size, av_free_buffer2,
            std::make_unique<webrtc::VideoFrame>(webrtc::VideoFrame::Builder()
                                                     .set_video_frame_buffer(frame_buffer)
                                                     .set_rotation(webrtc::kVideoRotation_0)
                                                     .set_timestamp_us(0)
                                                     .build())
                .release(),
            0
        );
        RTC_CHECK(av_frame->buf[0]);
        return 0;
    }

    void AvDecoder::av_free_buffer2(void* opaque, bytes::byte*) {
        const auto* video_frame = static_cast<webrtc::VideoFrame*>(opaque);
        delete video_frame;
    }

    webrtc::VideoDecoder::DecoderInfo AvDecoder::GetDecoderInfo() const {
        DecoderInfo info;
        if (!av_context_ || !av_context_->codec) {
            info.implementation_name = "FFmpeg";
            return info;
        }
        const auto* device = av_context_->hw_device_ctx ? reinterpret_cast<const AVHWDeviceContext*>(av_context_->hw_device_ctx->data) : nullptr;
        info.is_hardware_accelerated = device && !hardware_lost_;
        info.implementation_name = std::string("FFmpeg ") + av_context_->codec->name + (info.is_hardware_accelerated ? std::string(" with ") + av_hwdevice_get_type_name(device->type) : " in software");
        return info;
    }

    bool AvDecoder::attach(const AVCodec* codec, const std::optional<HardwareAdapter>& adapter) {
        for (const AVCodecHWConfig* config : HardwareDevice::configs(codec, AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX, adapter)) {
            AVBufferRef* device = nullptr;
            if (HardwareDevice::create(&device, config->device_type, adapter) < 0) {
                continue;
            }
            av_context_->hw_device_ctx = device;
            av_context_->extra_hw_frames = kExtraHardwareFrames;
            av_context_->get_format = av_get_format;
            hardware_format_ = config->pix_fmt;
            RTC_LOG(LS_INFO) << "Hardware decoding " << codec->name << " with " << (adapter ? adapter->id() : av_hwdevice_get_type_name(config->device_type));
            return true;
        }
        return false;
    }

    void AvDecoder::attach_hardware_device(const AVCodec* codec) {
        if (adapter_ && attach(codec, adapter_)) {
            return;
        }
        if (adapter_) {
            RTC_LOG(LS_WARNING) << "The GPU " << adapter_->id() << " can't decode with " << codec->name << ", choosing one automatically";
        }
        attach(codec, std::nullopt);
    }

    AVPixelFormat AvDecoder::av_get_format(AVCodecContext* context, const AVPixelFormat* formats) {
        auto* decoder = static_cast<AvDecoder*>(context->opaque);
        AVPixelFormat software = AV_PIX_FMT_NONE;
        for (const AVPixelFormat* format = formats; *format != AV_PIX_FMT_NONE; format++) {
            if (*format == decoder->hardware_format_) {
                return *format;
            }
            if (software == AV_PIX_FMT_NONE && !(av_pix_fmt_desc_get(*format)->flags & AV_PIX_FMT_FLAG_HWACCEL)) {
                software = *format;
            }
        }
        decoder->hardware_lost_ = true;
        return decoder->hardware_only_ ? AV_PIX_FMT_NONE : software;
    }

    AVPixelFormat AvDecoder::software_format() const {
        auto* frames = reinterpret_cast<AVHWFramesContext*>(av_frame_->hw_frames_ctx->data);
        if (frames->device_ctx->type == AV_HWDEVICE_TYPE_AMF && av_context_->sw_pix_fmt != AV_PIX_FMT_NONE) {
            frames->sw_format = av_context_->sw_pix_fmt;
        }
        return frames->sw_format;
    }

    int32_t AvDecoder::fall_back_to_software(const std::string& reason) {
        RTC_LOG(LS_WARNING) << "The hardware decoder " << reason << ", decoding " << webrtc::CodecTypeToPayloadString(codec_type_) << " in software";
        hardware_errors_ = 0;
        if (hardware_only_) {
            return WEBRTC_VIDEO_CODEC_FALLBACK_SOFTWARE;
        }
        software_only_ = true;
        if (!settings_ || !Configure(*settings_)) {
            report_error();
            return WEBRTC_VIDEO_CODEC_ERROR;
        }
        fell_back_ = true;
        return WEBRTC_VIDEO_CODEC_OK;
    }

    int32_t AvDecoder::decoding_error(const char* call, const int result) {
        char reason[AV_ERROR_MAX_STRING_SIZE] = {};
        av_strerror(result, reason, sizeof(reason));
        RTC_LOG(LS_ERROR) << call << " error: " << reason;
        if (!software_only_ && av_context_->hw_device_ctx && ++hardware_errors_ >= kMaxHardwareErrors) {
            return fall_back_to_software(std::string("keeps failing with ") + reason);
        }
        report_error();
        return WEBRTC_VIDEO_CODEC_ERROR;
    }

    void AvDecoder::prefetch(const webrtc::scoped_refptr<HardwareFrameBuffer>& buffer) {
        const int width = downloader_->width();
        const int height = downloader_->height();
        if (width <= 0 || height <= 0) {
            return;
        }
        buffer->prescale(width, height);
    }

    bool AvDecoder::discard_colors() const {
        if (hdr_ != wrtc::models::HdrMapping::Off || !ToneMapper::needs_mapping(av_frame_.get())) {
            return false;
        }
        ToneMapper::mark_bt709(av_frame_.get());
        return true;
    }

    int32_t AvDecoder::deliver_hardware_frame(const webrtc::EncodedImage& input_image, const std::optional<int> qp, const bool discarded) {
        if (const AVPixelFormat format = software_format(); !HardwareFrameBuffer::supported(format)) {
            av_frame_unref(av_frame_.get());
            return fall_back_to_software(std::string("outputs ") + av_get_pix_fmt_name(format));
        }
        const auto buffer = HardwareFrameBuffer::create(av_frame_.get(), downloader_);
        if (!buffer) {
            av_frame_unref(av_frame_.get());
            report_error();
            return WEBRTC_VIDEO_CODEC_ERROR;
        }
        format_checked_ = true;
        pending_.clear();
        if (ToneMapper::needs_mapping(av_frame_.get()) && !downloader_->converts_colors(av_frame_.get())) {
            prefetch(buffer);
        }
        deliver(buffer, input_image, qp, discarded || ToneMapper::needs_mapping(av_frame_.get()));
        av_frame_unref(av_frame_.get());
        return WEBRTC_VIDEO_CODEC_OK;
    }

    void AvDecoder::deliver(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer, const webrtc::EncodedImage& input_image, const std::optional<int> qp, const bool tone_mapped) const {
        webrtc::ColorSpace color_space = input_image.ColorSpace() ? *input_image.ColorSpace() : extract_color_space(av_context_.get());
        if (tone_mapped) {
            color_space = webrtc::ColorSpace(webrtc::ColorSpace::PrimaryID::kBT709, webrtc::ColorSpace::TransferID::kBT709, webrtc::ColorSpace::MatrixID::kBT709, webrtc::ColorSpace::RangeID::kLimited);
        }
        auto decoded_frame = webrtc::VideoFrame::Builder()
                                 .set_video_frame_buffer(buffer)
                                 .set_rtp_timestamp(output_timestamp_)
                                 .set_color_space(color_space)
                                 .build();
        decoded_image_callback_->Decoded(decoded_frame, std::nullopt, qp);
    }

    bool AvDecoder::is_initialized() const {
        return av_context_ != nullptr;
    }

    int32_t AvDecoder::Decode(const webrtc::EncodedImage& input_image, bool, int64_t) {
        if (!hardware_only_ && !format_checked_ && is_initialized() && av_context_->hw_device_ctx) {
            if (pending_.size() >= kMaxPendingImages) {
                format_checked_ = true;
                pending_.clear();
            } else {
                pending_.push_back(input_image);
            }
        }
        int32_t result = decode(input_image);
        if (!fell_back_) {
            return result;
        }
        fell_back_ = false;
        const auto pending = std::move(pending_);
        pending_.clear();
        for (const auto& image : pending) {
            result = decode(image);
        }
        return result;
    }

    void AvDecoder::apply_color_space(const webrtc::EncodedImage& input_image) const {
        const auto* color_space = input_image.ColorSpace();
        if (!color_space) {
            return;
        }
        if (color_space->primaries() != webrtc::ColorSpace::PrimaryID::kUnspecified) {
            av_context_->color_primaries = static_cast<AVColorPrimaries>(color_space->primaries());
        }
        if (color_space->transfer() != webrtc::ColorSpace::TransferID::kUnspecified) {
            av_context_->color_trc = static_cast<AVColorTransferCharacteristic>(color_space->transfer());
        }
    }

    int32_t AvDecoder::decode(const webrtc::EncodedImage& input_image) {
        if (!is_initialized()) {
            report_error();
            return WEBRTC_VIDEO_CODEC_UNINITIALIZED;
        }
        if (!decoded_image_callback_) {
            RTC_LOG(LS_WARNING)
                << "Configure() has been called, but a callback function "
                   "has not been set with RegisterDecodeCompleteCallback()";
            report_error();
            return WEBRTC_VIDEO_CODEC_UNINITIALIZED;
        }

        if (!input_image.data() || !input_image.size()) {
            report_error();
            return WEBRTC_VIDEO_CODEC_ERR_PARAMETER;
        }
        apply_color_space(input_image);

        const std::unique_ptr<AVPacket, AVPacketDeleter> packet(av_packet_alloc());
        if (!packet) {
            report_error();
            return WEBRTC_VIDEO_CODEC_ERROR;
        }

        packet->data = const_cast<bytes::byte*>(input_image.data());
        if (input_image.size() > static_cast<size_t>(std::numeric_limits<int>::max())) {
            report_error();
            return WEBRTC_VIDEO_CODEC_ERROR;
        }
        packet->size = static_cast<int>(input_image.size());
        int result = avcodec_send_packet(av_context_.get(), packet.get());
        if (result == AVERROR(EAGAIN)) {
            if (const int32_t drained = receive(input_image); drained != WEBRTC_VIDEO_CODEC_OK) {
                return drained;
            }
            result = avcodec_send_packet(av_context_.get(), packet.get());
        }
        if (result < 0 && !(hardware_only_ && hardware_lost_)) {
            return decoding_error("avcodec_send_packet", result);
        }
        if (result >= 0) {
            queue_timestamp(input_image.RtpTimestamp());
        }
        return receive(input_image);
    }

    void AvDecoder::queue_timestamp(const uint32_t timestamp) {
        const auto position = std::ranges::find_if(timestamps_, [timestamp](const uint32_t queued) { return static_cast<int32_t>(queued - timestamp) > 0; });
        timestamps_.insert(position, timestamp);
        if (timestamps_.size() > kMaxQueuedTimestamps) {
            timestamps_.pop_front();
        }
    }

    uint32_t AvDecoder::next_timestamp(const uint32_t fallback) {
        if (timestamps_.empty()) {
            return fallback;
        }
        const uint32_t timestamp = timestamps_.front();
        timestamps_.pop_front();
        return timestamp;
    }

    int32_t AvDecoder::receive(const webrtc::EncodedImage& input_image) {
        const int result = avcodec_receive_frame(av_context_.get(), av_frame_.get());
        if (hardware_only_ && (hardware_lost_ || (result == 0 && av_frame_->format != hardware_format_))) {
            RTC_LOG(LS_WARNING) << "Hardware decoding " << webrtc::CodecTypeToPayloadString(codec_type_) << " is not supported, falling back to software";
            av_frame_unref(av_frame_.get());
            return WEBRTC_VIDEO_CODEC_FALLBACK_SOFTWARE;
        }
        if (result == AVERROR(EAGAIN)) {
            return WEBRTC_VIDEO_CODEC_OK;
        }
        if (result < 0) {
            return decoding_error("avcodec_receive_frame", result);
        }
        hardware_errors_ = 0;
        output_timestamp_ = next_timestamp(input_image.RtpTimestamp());
        const bool discarded = discard_colors();
        std::optional<int> qp;
        if (bitstream_parser_) {
            bitstream_parser_->ParseBitstream(input_image);
            qp = bitstream_parser_->GetLastSliceQp();
        }
        if (av_frame_->format == hardware_format_) {
            return deliver_hardware_frame(input_image, qp, discarded);
        }

        const auto* input_frame = static_cast<webrtc::VideoFrame*>(av_buffer_get_opaque(av_frame_->buf[0]));
        RTC_DCHECK(input_frame);
        const webrtc::scoped_refptr<webrtc::VideoFrameBuffer> frame_buffer = input_frame->video_frame_buffer();

        const webrtc::VideoFrameBuffer::Type video_frame_buffer_type = frame_buffer->type();

        webrtc::scoped_refptr<webrtc::VideoFrameBuffer> cropped_buffer;
        switch (video_frame_buffer_type) {
        case webrtc::VideoFrameBuffer::Type::kI420:
            cropped_buffer = webrtc::WrapI420Buffer(
                av_frame_->width, av_frame_->height, av_frame_->data[kYPlaneIndex],
                av_frame_->linesize[kYPlaneIndex], av_frame_->data[kUPlaneIndex],
                av_frame_->linesize[kUPlaneIndex], av_frame_->data[kVPlaneIndex],
                av_frame_->linesize[kVPlaneIndex],
                // ReSharper disable once CppLambdaCaptureNeverUsed
                [frame_buffer] {}
            );
            break;
        case webrtc::VideoFrameBuffer::Type::kI444:
            cropped_buffer = webrtc::WrapI444Buffer(
                av_frame_->width, av_frame_->height, av_frame_->data[kYPlaneIndex],
                av_frame_->linesize[kYPlaneIndex], av_frame_->data[kUPlaneIndex],
                av_frame_->linesize[kUPlaneIndex], av_frame_->data[kVPlaneIndex],
                av_frame_->linesize[kVPlaneIndex],
                // ReSharper disable once CppLambdaCaptureNeverUsed
                [frame_buffer] {}
            );
            break;
        case webrtc::VideoFrameBuffer::Type::kI422:
            cropped_buffer = webrtc::WrapI422Buffer(
                av_frame_->width, av_frame_->height, av_frame_->data[kYPlaneIndex],
                av_frame_->linesize[kYPlaneIndex], av_frame_->data[kUPlaneIndex],
                av_frame_->linesize[kUPlaneIndex], av_frame_->data[kVPlaneIndex],
                av_frame_->linesize[kVPlaneIndex],
                // ReSharper disable once CppLambdaCaptureNeverUsed
                [frame_buffer] {}
            );
            break;
        case webrtc::VideoFrameBuffer::Type::kI010:
            cropped_buffer = webrtc::WrapI010Buffer(
                av_frame_->width, av_frame_->height,
                reinterpret_cast<const uint16_t*>(av_frame_->data[kYPlaneIndex]),
                av_frame_->linesize[kYPlaneIndex] / 2,
                reinterpret_cast<const uint16_t*>(av_frame_->data[kUPlaneIndex]),
                av_frame_->linesize[kUPlaneIndex] / 2,
                reinterpret_cast<const uint16_t*>(av_frame_->data[kVPlaneIndex]),
                av_frame_->linesize[kVPlaneIndex] / 2,
                // ReSharper disable once CppLambdaCaptureNeverUsed
                [frame_buffer] {}
            );
            break;
        case webrtc::VideoFrameBuffer::Type::kI210:
            cropped_buffer = webrtc::WrapI210Buffer(
                av_frame_->width, av_frame_->height,
                reinterpret_cast<const uint16_t*>(av_frame_->data[kYPlaneIndex]),
                av_frame_->linesize[kYPlaneIndex] / 2,
                reinterpret_cast<const uint16_t*>(av_frame_->data[kUPlaneIndex]),
                av_frame_->linesize[kUPlaneIndex] / 2,
                reinterpret_cast<const uint16_t*>(av_frame_->data[kVPlaneIndex]),
                av_frame_->linesize[kVPlaneIndex] / 2,
                // ReSharper disable once CppLambdaCaptureNeverUsed
                [frame_buffer] {}
            );
            break;
        case webrtc::VideoFrameBuffer::Type::kI410:
            cropped_buffer = webrtc::WrapI410Buffer(
                av_frame_->width, av_frame_->height,
                reinterpret_cast<const uint16_t*>(av_frame_->data[kYPlaneIndex]),
                av_frame_->linesize[kYPlaneIndex] / 2,
                reinterpret_cast<const uint16_t*>(av_frame_->data[kUPlaneIndex]),
                av_frame_->linesize[kUPlaneIndex] / 2,
                reinterpret_cast<const uint16_t*>(av_frame_->data[kVPlaneIndex]),
                av_frame_->linesize[kVPlaneIndex] / 2,
                // ReSharper disable once CppLambdaCaptureNeverUsed
                [frame_buffer] {}
            );
            break;
        default:
            RTC_LOG(LS_ERROR) << "frame_buffer type: " << static_cast<int32_t>(video_frame_buffer_type) << " is not supported!";
            // ReSharper disable once CppDFAUnreachableCode
            report_error();
            return WEBRTC_VIDEO_CODEC_ERROR;
        }

        const bool mapped = video_frame_buffer_type == webrtc::VideoFrameBuffer::Type::kI010 && ToneMapper::needs_mapping(av_frame_.get());
        if (mapped) {
            if (auto buffer = HdrFrameBuffer::create(cropped_buffer, av_frame_.get(), downloader_)) {
                cropped_buffer = std::move(buffer);
            }
        }
        deliver(cropped_buffer, input_image, qp, discarded || mapped);
        av_frame_unref(av_frame_.get());
        input_frame = nullptr;
        return WEBRTC_VIDEO_CODEC_OK;
    }
} // ffmpeg
#endif
