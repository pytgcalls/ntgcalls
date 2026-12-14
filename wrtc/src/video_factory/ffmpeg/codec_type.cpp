//
// Created by Lauren on 01/12/26.
//

#ifndef IS_ANDROID
#include <common_video/h264/h264_bitstream_parser.h>
#include <common_video/h265/h265_bitstream_parser.h>
#include <wrtc/video_factory/ffmpeg/codec_type.hpp>

namespace ffmpeg {
    AVCodecID codec_id(const webrtc::VideoCodecType codec_type) {
        if (codec_type == webrtc::kVideoCodecH265) {
            return AV_CODEC_ID_HEVC;
        }
        if (codec_type == webrtc::kVideoCodecAV1) {
            return AV_CODEC_ID_AV1;
        }
        if (codec_type == webrtc::kVideoCodecVP9) {
            return AV_CODEC_ID_VP9;
        }
        if (codec_type == webrtc::kVideoCodecVP8) {
            return AV_CODEC_ID_VP8;
        }
        return AV_CODEC_ID_H264;
    }

    std::unique_ptr<webrtc::BitstreamParser> create_bitstream_parser(const webrtc::VideoCodecType codec_type) {
        if (codec_type == webrtc::kVideoCodecH265) {
            return std::make_unique<webrtc::H265BitstreamParser>();
        }
        if (codec_type == webrtc::kVideoCodecH264) {
            return std::make_unique<webrtc::H264BitstreamParser>();
        }
        return nullptr;
    }
} // ffmpeg
#endif
