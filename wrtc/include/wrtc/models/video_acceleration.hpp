//
// Created by Lauren on 07/12/26.
//

#pragma once

#include <map>
#include <optional>
#include <string>
#include <wrtc/models/hdr_mapping.hpp>

namespace wrtc::models {
    struct VideoAcceleration {
        static constexpr auto kSoftware = "software";
        static constexpr auto kDecoderParam = "x-ntg-decoder";
        static constexpr auto kEncoderParam = "x-ntg-encoder";
        static constexpr auto kHdrParam = "x-ntg-hdr";
        static constexpr auto kAdaptiveFpsParam = "x-ntg-adaptive-fps";

        std::optional<std::string> decoder;
        std::optional<std::string> encoder;
        HdrMapping hdr = HdrMapping::Auto;
        bool adaptive_fps = false;

        [[nodiscard]] bool software_decoding() const;

        [[nodiscard]] bool software_encoding() const;

        void apply(std::map<std::string, std::string>& parameters) const;

        static VideoAcceleration from(const std::map<std::string, std::string>& parameters);

        bool operator==(const VideoAcceleration& rhs) const = default;
    };
} // wrtc::models
