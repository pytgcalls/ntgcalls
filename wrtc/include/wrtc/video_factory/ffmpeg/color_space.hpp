//
// Created by Lauren on 06/11/24.
//

#pragma once

#ifndef IS_ANDROID
#include <api/video/color_space.h>

extern "C" {
#include <libavcodec/avcodec.h>
}

namespace ffmpeg {

    webrtc::ColorSpace extract_color_space(const AVCodecContext* codec);

} // ffmpeg
#endif
