//
// Created by Lauren on 01/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <string>
#include <vector>
#include <wrtc/video_factory/video_decoder_config.hpp>
#include <wrtc/video_factory/video_encoder_config.hpp>

namespace ffmpeg {

    std::string codec_names(const std::vector<std::string>& codecs);

    void log_gpus();

    void add_hardware_encoder(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders, webrtc::VideoCodecType codec_type, std::vector<webrtc::SdpVideoFormat> formats);

    void add_encoders(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders);

    void add_hardware_decoder(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders, webrtc::VideoCodecType codec_type, webrtc::SdpVideoFormat format, std::function<std::unique_ptr<webrtc::VideoDecoder>()> software);

    void add_decoders(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders);

    void add_software_decoders(std::vector<wrtc::video_factory::VideoDecoderConfig>& decoders);

} // ffmpeg

#endif
