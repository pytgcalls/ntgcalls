//
// Created by Lauren on 01/12/26.
//

#pragma once

#ifndef IS_ANDROID
extern "C" {
#include <libavutil/buffer.h>
}

namespace ffmpeg {

    struct AVBufferDeleter {
        void operator()(AVBufferRef* ptr) const {
            av_buffer_unref(&ptr);
        }
    };

} // ffmpeg
#endif
