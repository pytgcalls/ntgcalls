//
// Created by Lauren on 07/12/26.
//

#include <charconv>
#include <wrtc/models/video_acceleration.hpp>

namespace wrtc::models {
    bool VideoAcceleration::software_decoding() const {
        return decoder == kSoftware;
    }

    bool VideoAcceleration::software_encoding() const {
        return encoder == kSoftware;
    }

    void VideoAcceleration::apply(std::map<std::string, std::string>& parameters) const {
        if (decoder) {
            parameters[kDecoderParam] = *decoder;
        }
        if (encoder) {
            parameters[kEncoderParam] = *encoder;
        }
        if (hdr != HdrMapping::Auto) {
            parameters[kHdrParam] = std::to_string(static_cast<int>(hdr));
        }
        if (adaptive_fps) {
            parameters[kAdaptiveFpsParam] = "1";
        }
    }

    VideoAcceleration VideoAcceleration::from(const std::map<std::string, std::string>& parameters) {
        VideoAcceleration acceleration;
        if (const auto it = parameters.find(kDecoderParam); it != parameters.end()) {
            acceleration.decoder = it->second;
        }
        if (const auto it = parameters.find(kEncoderParam); it != parameters.end()) {
            acceleration.encoder = it->second;
        }
        if (const auto it = parameters.find(kHdrParam); it != parameters.end()) {
            int value = 0;
            if (std::from_chars(it->second.data(), it->second.data() + it->second.size(), value).ec == std::errc() && value >= static_cast<int>(HdrMapping::Auto) && value <= static_cast<int>(HdrMapping::Off)) {
                acceleration.hdr = static_cast<HdrMapping>(value);
            }
        }
        acceleration.adaptive_fps = parameters.contains(kAdaptiveFpsParam);
        return acceleration;
    }
} // wrtc::models
