//
// Created by Lauren on 07/12/26.
//

#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>
#include <api/video/video_codec_type.h>
#include <api/video_codecs/sdp_video_format.h>
#include <wrtc/models/gpu_info.hpp>

namespace wrtc::video_factory {

    class SoftwareDevice {
        static std::vector<std::string> codec_names(const std::vector<webrtc::SdpVideoFormat>& formats);

    public:
        static constexpr std::array kCodecs = {
            webrtc::kVideoCodecH264,
            webrtc::kVideoCodecH265,
            webrtc::kVideoCodecVP8,
            webrtc::kVideoCodecVP9,
            webrtc::kVideoCodecAV1,
        };

        static std::optional<std::string> name();

        static models::GpuInfo info(const std::vector<webrtc::SdpVideoFormat>& decoders, const std::vector<webrtc::SdpVideoFormat>& encoders);
    };

} // wrtc::video_factory
