//
// Created by Lauren on 01/12/26.
//

#pragma once

#ifndef IS_ANDROID
extern "C" {
#include <libavutil/frame.h>
}

namespace ffmpeg {

    struct AVFrameDeleter {
        void operator()(AVFrame* ptr) const {
            av_frame_free(&ptr);
        }
    };

} // ffmpeg
#endif
