//
// Created by Lauren on 01/12/26.
//

#ifndef IS_ANDROID
#include <format>
#include <map>
#include <mutex>
#include <string>
#include <string_view>
#include <absl/strings/str_join.h>
#include <api/environment/environment_factory.h>
#include <api/video_codecs/video_decoder_software_fallback_wrapper.h>
#include <media/base/media_constants.h>
#include <modules/video_coding/codecs/av1/av1_svc_config.h>
#include <modules/video_coding/codecs/h264/include/h264.h>
#include <modules/video_coding/codecs/vp8/include/vp8.h>
#include <modules/video_coding/codecs/vp9/include/vp9.h>
#include <rtc_base/logging.h>
#if !defined(__arm__) || defined(__aarch64__) || defined(__ARM_NEON__)
#include <modules/video_coding/codecs/av1/dav1d_decoder.h>
#endif
#include <wrtc/video_factory/ffmpeg/av_decoder.hpp>
#include <wrtc/video_factory/ffmpeg/codec_type.hpp>
#include <wrtc/video_factory/ffmpeg/ffmpeg.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_encoder.hpp>

namespace ffmpeg {

    std::string describe_hardware_codecs(const std::map<std::string, std::vector<std::string>>& codecs) {
        if (codecs.empty()) {
            return "none";
        }
        std::vector<std::string> groups;
        for (const auto& [api, names] : codecs) {
            groups.push_back(std::format("{} with {}", absl::StrJoin(names, ", "), api));
        }
        return absl::StrJoin(groups, "; ");
    }

    void log_hardware_codecs() {
        std::map<std::string, std::vector<std::string>> encoders, decoders;
        for (const auto codec_type : kHardwareCodecs) {
            const AVCodecID id = codec_id(codec_type);
            if (const AVCodec* codec = HardwareEncoder::find(id)) {
                const std::string_view name = codec->name;
                encoders[std::string(name.substr(name.rfind('_') + 1))].emplace_back(avcodec_get_name(id));
            }
            if (const auto device = AvDecoder::hardware_device(id)) {
                decoders[av_hwdevice_get_type_name(*device)].emplace_back(avcodec_get_name(id));
            }
        }
        RTC_LOG(LS_INFO) << "Hardware encoders: " << describe_hardware_codecs(encoders);
        RTC_LOG(LS_INFO) << "Hardware decoders: " << describe_hardware_codecs(decoders);
    }

    void add_hardware_encoder(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders, webrtc::VideoCodecType codec_type, std::vector<webrtc::SdpVideoFormat> formats) {
        encoders.emplace_back(
            [codec_type, formats = std::move(formats)] {
                if (!HardwareEncoder::find(codec_id(codec_type))) {
                    return std::vector<webrtc::SdpVideoFormat>{};
                }
                return formats;
            },
            [codec_type](const webrtc::SdpVideoFormat& format) {
                auto adapter = HardwareAdapter::parse(wrtc::models::VideoAcceleration::from(format.parameters).encoder);
                const AVCodec* codec = HardwareEncoder::find(codec_id(codec_type), adapter);
                if (!codec && adapter) {
                    RTC_LOG(LS_WARNING) << "The GPU " << adapter->id() << " can't encode " << webrtc::CodecTypeToPayloadString(codec_type) << ", choosing one automatically";
                    adapter.reset();
                    codec = HardwareEncoder::find(codec_id(codec_type));
                }
                return std::make_unique<HardwareEncoder>(codec, codec_type, adapter);
            }
        );
    }

    void add_encoders(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders) {
        static std::once_flag logged;
        std::call_once(logged, log_hardware_codecs);
        add_hardware_encoder(encoders, webrtc::kVideoCodecAV1, {webrtc::SdpVideoFormat(webrtc::kAv1CodecName, webrtc::CodecParameterMap(), webrtc::LibaomAv1EncoderSupportedScalabilityModes())});
        add_hardware_encoder(encoders, webrtc::kVideoCodecVP9, {webrtc::SdpVideoFormat::VP9Profile0()});
        add_hardware_encoder(encoders, webrtc::kVideoCodecVP8, {webrtc::SdpVideoFormat::VP8()});
        add_hardware_encoder(encoders, webrtc::kVideoCodecH265, {webrtc::SdpVideoFormat(webrtc::kH265CodecName)});
        add_hardware_encoder(encoders, webrtc::kVideoCodecH264, {
            CreateH264Format(webrtc::H264Profile::kProfileConstrainedHigh, webrtc::H264Level::kLevel3_1, "1", true),
            CreateH264Format(webrtc::H264Profile::kProfileBaseline, webrtc::H264Level::kLevel3_1, "1", true),
            CreateH264Format(webrtc::H264Profile::kProfileConstrainedBaseline, webrtc::H264Level::kLevel3_1, "1", true),
        });
    }

    void add_hardware_decoder(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders, webrtc::VideoCodecType codec_type, webrtc::SdpVideoFormat format, std::function<std::unique_ptr<webrtc::VideoDecoder>()> software) {
        decoders.emplace_back(
            [codec_type, format = std::move(format)] {
                if (!AvDecoder::hardware_available(codec_id(codec_type))) {
                    return std::vector<webrtc::SdpVideoFormat>{};
                }
                return std::vector{format};
            },
            [codec_type, software = std::move(software)](const webrtc::SdpVideoFormat& sdp_format) -> std::unique_ptr<webrtc::VideoDecoder> {
                const auto acceleration = wrtc::models::VideoAcceleration::from(sdp_format.parameters);
                if (acceleration.software_decoding()) {
                    return software();
                }
                return webrtc::CreateVideoDecoderSoftwareFallbackWrapper(webrtc::CreateEnvironment(), software(), std::make_unique<AvDecoder>(codec_type, acceleration, true));
            }
        );
    }

    void add_decoders(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders) {
#if !defined(__arm__) || defined(__aarch64__) || defined(__ARM_NEON__)
        add_hardware_decoder(decoders, webrtc::kVideoCodecAV1, webrtc::SdpVideoFormat::AV1Profile0(), [] {
            return webrtc::CreateDav1dDecoder();
        });
#endif
        add_hardware_decoder(decoders, webrtc::kVideoCodecVP9, webrtc::SdpVideoFormat::VP9Profile0(), [] {
            return webrtc::VP9Decoder::Create();
        });
        add_hardware_decoder(decoders, webrtc::kVideoCodecVP8, webrtc::SdpVideoFormat::VP8(), [] {
            return CreateVp8Decoder(webrtc::CreateEnvironment());
        });
    }

    void add_software_decoders(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders) {
        for (const auto codec_type : {webrtc::kVideoCodecH265, webrtc::kVideoCodecH264}) {
            decoders.emplace_back(
                codec_type,
                [codec_type](const webrtc::SdpVideoFormat& format) {
                    return std::make_unique<AvDecoder>(codec_type, wrtc::models::VideoAcceleration::from(format.parameters));
                }
            );
        }
    }
} // ffmpeg

#endif
