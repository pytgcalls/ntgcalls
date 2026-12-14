//
// Created by Lauren on 01/12/26.
//

#pragma once

#ifndef IS_ANDROID
extern "C" {
#include <libavcodec/packet.h>
}

namespace ffmpeg {

    struct AVPacketDeleter {
        void operator()(AVPacket* ptr) const {
            av_packet_free(&ptr);
        }
    };

} // ffmpeg
#endif
