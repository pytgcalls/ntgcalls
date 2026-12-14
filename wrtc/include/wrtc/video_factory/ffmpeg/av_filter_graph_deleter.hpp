//
// Created by Lauren on 04/12/26.
//

#pragma once

#ifndef IS_ANDROID
extern "C" {
#include <libavfilter/avfilter.h>
}

namespace ffmpeg {

    struct AVFilterGraphDeleter {
        void operator()(AVFilterGraph* ptr) const {
            avfilter_graph_free(&ptr);
        }
    };

} // ffmpeg
#endif
