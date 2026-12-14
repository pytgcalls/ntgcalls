//
// Created by Lauren on 03/12/26.
//

#pragma once

#include <cstdint>
#include <api/video/video_codec_type.h>
#include <modules/video_coding/include/video_codec_interface.h>

namespace wrtc::video_factory {

    class CodecSpecific {
    public:
        static webrtc::CodecSpecificInfo info(webrtc::VideoCodecType codec_type, bool keyframe, uint16_t width, uint16_t height);
    };

} // wrtc::video_factory
