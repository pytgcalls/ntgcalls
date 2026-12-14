//
// Created by Lauren on 06/12/26.
//

#pragma once

#include <optional>
#include <api/video/encoded_image.h>
#include <wrtc/video_factory/passthrough/decode_target.hpp>

namespace wrtc::video_factory {
    struct DecodeJob {
        webrtc::EncodedImage image;
        std::optional<DecodeTarget> target;
    };
} // wrtc::video_factory
