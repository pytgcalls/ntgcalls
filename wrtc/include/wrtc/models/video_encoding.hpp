//
// Created by Lauren on 20/11/26.
//

#pragma once
#include <memory>
#include <optional>
#include <wrtc/models/codec.hpp>
#include <wrtc/models/resolution_limit.hpp>
#include <wrtc/models/video_acceleration.hpp>
#include <wrtc/utils/encoded/encoded_queue.hpp>

namespace wrtc::models {
    struct VideoEncoding {
        std::shared_ptr<utils::encoded::EncodedQueue> passthrough;
        std::optional<Codec> codec;
        VideoAcceleration acceleration;
        std::optional<uint32_t> max_bitrate;
        ResolutionLimit max_resolution;

        bool operator==(const VideoEncoding& rhs) const = default;
    };
} // wrtc::models
