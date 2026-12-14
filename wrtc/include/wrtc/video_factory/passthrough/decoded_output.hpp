//
// Created by Lauren on 06/12/26.
//

#pragma once

#include <api/video/video_frame.h>
#include <wrtc/video_factory/passthrough/decode_target.hpp>

namespace wrtc::video_factory {
    struct DecodedOutput {
        webrtc::VideoFrame frame;
        DecodeTarget target;
    };
} // wrtc::video_factory
