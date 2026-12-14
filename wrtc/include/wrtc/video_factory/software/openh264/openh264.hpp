//
// Created by Lauren on 04/11/24.
//

#pragma once

#ifndef IS_ANDROID
#include <wrtc/video_factory/video_encoder_config.hpp>

namespace openh264 {

    void add_encoders(std::vector<wrtc::video_factory::VideoEncoderConfig>& encoders);

} // openh264

#endif
