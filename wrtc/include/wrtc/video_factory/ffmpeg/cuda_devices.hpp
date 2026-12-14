//
// Created by Lauren on 07/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <string>
#include <vector>

namespace ffmpeg {

    class CudaDevices {
        static constexpr int kMaxNameLength = 256;

        static void* library();

        static void* symbol(void* library, const char* name);

    public:
        static std::vector<std::string> names();
    };

} // ffmpeg
#endif
