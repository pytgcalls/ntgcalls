//
// Created by Lauren on 01/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <array>
#include <map>
#include <string>
#include <vector>
#include <wrtc/video_factory/video_decoder_config.hpp>
#include <wrtc/video_factory/video_encoder_config.hpp>

namespace ffmpeg {

    constexpr std::array kHardwareCodecs = {webrtc::kVideoCodecH264, webrtc::kVideoCodecH265, webrtc::kVideoCodecVP8, webrtc::kVideoCodecVP9, webrtc::kVideoCodecAV1};

    std::string describe_hardware_codecs(const std::map<std::string, std::vector<std::string>>& codecs);

    void log_hardware_codecs();

    void add_hardware_encoder(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders, webrtc::VideoCodecType codec_type, std::vector<webrtc::SdpVideoFormat> formats);

    void add_encoders(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders);

    void add_hardware_decoder(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders, webrtc::VideoCodecType codec_type, webrtc::SdpVideoFormat format, std::function<std::unique_ptr<webrtc::VideoDecoder>()> software);

    void add_decoders(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders);

    void add_software_decoders(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders);

} // ffmpeg

#endif
