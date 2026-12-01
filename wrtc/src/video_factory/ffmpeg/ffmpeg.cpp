//
// Created by Lauren on 01/12/26.
//

#ifndef IS_ANDROID
#include <media/base/media_constants.h>
#include <modules/video_coding/codecs/av1/av1_svc_config.h>
#include <modules/video_coding/codecs/h264/include/h264.h>
#include <wrtc/video_factory/ffmpeg/av_decoder.hpp>
#include <wrtc/video_factory/ffmpeg/codec_type.hpp>
#include <wrtc/video_factory/ffmpeg/ffmpeg.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_encoder.hpp>

namespace ffmpeg {

    void add_hardware_encoder(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders, webrtc::VideoCodecType codec_type, std::vector<webrtc::SdpVideoFormat> formats) {
        encoders.emplace_back(
            [codec_type, formats = std::move(formats)] {
                if (!HardwareEncoder::find(codec_id(codec_type))) {
                    return std::vector<webrtc::SdpVideoFormat>{};
                }
                return formats;
            },
            [codec_type](const auto&) {
                return std::make_unique<HardwareEncoder>(HardwareEncoder::find(codec_id(codec_type)), codec_type);
            }
        );
    }

    void add_encoders(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders) {
        add_hardware_encoder(encoders, webrtc::kVideoCodecAV1, {webrtc::SdpVideoFormat(webrtc::kAv1CodecName, webrtc::CodecParameterMap(), webrtc::LibaomAv1EncoderSupportedScalabilityModes())});
        add_hardware_encoder(encoders, webrtc::kVideoCodecH265, {webrtc::SdpVideoFormat(webrtc::kH265CodecName)});
        add_hardware_encoder(encoders, webrtc::kVideoCodecH264, {
            CreateH264Format(webrtc::H264Profile::kProfileBaseline, webrtc::H264Level::kLevel3_1, "1", true),
            CreateH264Format(webrtc::H264Profile::kProfileConstrainedBaseline, webrtc::H264Level::kLevel3_1, "1", true),
        });
    }

    void add_decoders(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders) {
        for (const auto codec_type : {webrtc::kVideoCodecH265, webrtc::kVideoCodecH264}) {
            decoders.emplace_back(
                codec_type,
                [codec_type](const auto&) {
                    return std::make_unique<AvDecoder>(codec_type);
                }
            );
        }
    }
} // ffmpeg

#endif
