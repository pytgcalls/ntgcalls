//
// Created by Lauren on 05/12/26.
//

#pragma once

#include <api/video/encoded_image.h>

namespace wrtc::video_factory {
    class EncodedFrameSize {
    public:
        static void track(const webrtc::EncodedImage& image, uint16_t& width, uint16_t& height);
    };
} // wrtc::video_factory
