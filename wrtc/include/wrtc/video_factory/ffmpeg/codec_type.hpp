//
// Created by Lauren on 01/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <memory>
#include <api/video/video_codec_type.h>
#include <api/video_codecs/bitstream_parser.h>

extern "C" {
#include <libavcodec/codec_id.h>
}

namespace ffmpeg {

    AVCodecID codec_id(webrtc::VideoCodecType codec_type);

    std::unique_ptr<webrtc::BitstreamParser> create_bitstream_parser(webrtc::VideoCodecType codec_type);

} // ffmpeg
#endif
