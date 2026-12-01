//
// Created by Lauren on 01/12/26.
//

#pragma once

#ifndef IS_ANDROID
extern "C" {
#include <libavcodec/avcodec.h>
}

namespace ffmpeg {

    struct AVCodecContextDeleter {
        void operator()(AVCodecContext* ptr) const {
            avcodec_free_context(&ptr);
        }
    };

} // ffmpeg
#endif
