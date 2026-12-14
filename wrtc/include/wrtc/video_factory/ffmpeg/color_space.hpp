//
// Created by Lauren on 06/11/24.
//

#pragma once

#include <api/video/color_space.h>

extern "C" {
#include <libavcodec/avcodec.h>
}

namespace ffmpeg {

    webrtc::ColorSpace extract_color_space(AVColorPrimaries color_primaries, AVColorTransferCharacteristic color_trc, AVColorSpace colorspace, AVColorRange color_range);

    webrtc::ColorSpace extract_color_space(const AVCodecContext* codec);

    webrtc::ColorSpace extract_color_space(const AVCodecParameters* parameters);

} // ffmpeg
