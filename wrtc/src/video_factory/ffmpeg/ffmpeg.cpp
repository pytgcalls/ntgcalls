//
// Created by Lauren on 01/12/26.
//

#ifndef IS_ANDROID
#include <media/base/media_constants.h>
#include <wrtc/video_factory/ffmpeg/av_decoder.hpp>
#include <wrtc/video_factory/ffmpeg/codec_type.hpp>
#include <wrtc/video_factory/ffmpeg/ffmpeg.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_encoder.hpp>

namespace ffmpeg {

    void add_encoders(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders) {
        encoders.emplace_back(
            [] {
                if (!HardwareEncoder::find(codec_id(webrtc::kVideoCodecH265))) {
                    return std::vector<webrtc::SdpVideoFormat>{};
                }
                return std::vector{webrtc::SdpVideoFormat(webrtc::kH265CodecName)};
            },
            [](const auto&) {
                return std::make_unique<HardwareEncoder>(HardwareEncoder::find(codec_id(webrtc::kVideoCodecH265)), webrtc::kVideoCodecH265);
            }
        );
    }

    void add_decoders(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders) {
        decoders.emplace_back(
            webrtc::kVideoCodecH265,
            [](const auto&) {
                return std::make_unique<AvDecoder>(webrtc::kVideoCodecH265);
            }
        );
        decoders.emplace_back(
            webrtc::kVideoCodecH264,
            [](const auto&) {
                return std::make_unique<AvDecoder>(webrtc::kVideoCodecH264);
            }
        );
    }
} // ffmpeg

#endif
