//
// Created by Lauren on 02/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <initializer_list>

extern "C" {
#include <libavutil/hwcontext.h>
}

namespace ffmpeg {

    class HardwareDevice {
        static bool loadable(std::initializer_list<const char*> libraries);

        static bool libraries_available(AVHWDeviceType type);

    public:
        static int create(AVBufferRef** device, AVHWDeviceType type);
    };

} // ffmpeg
#endif
