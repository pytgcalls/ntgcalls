//
// Created by Lauren on 14/12/26.
//

#pragma once

#include <api/rtp_parameters.h>
#include <string>

namespace wrtc::models {
    struct ResolutionLimit {
        static constexpr auto kWidthParam = "x-ntg-max-width";
        static constexpr auto kHeightParam = "x-ntg-max-height";

        int width = 0;
        int height = 0;

        [[nodiscard]] bool active() const;

        [[nodiscard]] double factor(int source_width, int source_height) const;

        void apply(webrtc::CodecParameterMap& parameters) const;

        static int parse(const webrtc::CodecParameterMap& parameters, const std::string& key);

        static ResolutionLimit from(const webrtc::CodecParameterMap& parameters);

        bool operator==(const ResolutionLimit& rhs) const = default;
    };
} // wrtc::models
