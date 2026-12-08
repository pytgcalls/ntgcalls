//
// Created by Lauren on 08/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <memory>

namespace ffmpeg {

    class HardwareFrame;

    struct PendingFrame {
        std::weak_ptr<HardwareFrame> frame;
        int width = 0;
        int height = 0;
        bool download = false;
    };

} // ffmpeg
#endif
