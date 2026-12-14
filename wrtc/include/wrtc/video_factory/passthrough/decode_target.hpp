//
// Created by Lauren on 06/12/26.
//

#pragma once

#include <cstdint>

namespace wrtc::video_factory {
    struct DecodeTarget {
        uint32_t rtp_timestamp = 0;
        int64_t timestamp_us = 0;
        bool keyframe = false;
    };
} // wrtc::video_factory
