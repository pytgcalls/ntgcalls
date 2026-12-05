//
// Created by Lauren on 20/11/26.
//

#pragma once

#include <optional>
#include <api/video/color_space.h>
#include <wrtc/models/frame_data.hpp>
#include <wrtc/utils/binary.hpp>

namespace wrtc::utils::encoded {
    struct EncodedFrame {
        bytes::binary payload;
        models::FrameData frame_data;
        int64_t arrival_ms = 0;
        bool shown = true;
        bool rate_limited = false;
        bool reordered = false;
        std::optional<webrtc::ColorSpace> color_space;
    };
} // wrtc::utils::encoded
