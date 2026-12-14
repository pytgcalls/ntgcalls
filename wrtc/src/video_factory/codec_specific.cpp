//
// Created by Lauren on 03/12/26.
//

#include <modules/video_coding/codecs/interface/common_constants.h>
#include <wrtc/video_factory/codec_specific.hpp>

namespace wrtc::video_factory {
    webrtc::CodecSpecificInfo CodecSpecific::info(const webrtc::VideoCodecType codec_type, const bool keyframe, const uint16_t width, const uint16_t height) {
        webrtc::CodecSpecificInfo info;
        info.codecType = codec_type;
        info.end_of_picture = true;
        switch (codec_type) {
        case webrtc::kVideoCodecH264:
            info.codecSpecific.H264.packetization_mode = webrtc::H264PacketizationMode::NonInterleaved;
            info.codecSpecific.H264.temporal_idx = webrtc::kNoTemporalIdx;
            info.codecSpecific.H264.base_layer_sync = false;
            info.codecSpecific.H264.idr_frame = keyframe;
            break;
        case webrtc::kVideoCodecVP8:
            info.codecSpecific.VP8.nonReference = false;
            info.codecSpecific.VP8.temporalIdx = webrtc::kNoTemporalIdx;
            info.codecSpecific.VP8.layerSync = false;
            info.codecSpecific.VP8.keyIdx = webrtc::kNoKeyIdx;
            break;
        case webrtc::kVideoCodecVP9: {
            auto& vp9 = info.codecSpecific.VP9;
            vp9.first_frame_in_picture = true;
            vp9.inter_pic_predicted = !keyframe;
            vp9.flexible_mode = false;
            vp9.ss_data_available = keyframe;
            vp9.non_ref_for_inter_layer_pred = true;
            vp9.temporal_idx = webrtc::kNoTemporalIdx;
            vp9.temporal_up_switch = false;
            vp9.inter_layer_predicted = false;
            vp9.gof_idx = 0;
            vp9.num_spatial_layers = 1;
            vp9.first_active_layer = 0;
            vp9.spatial_layer_resolution_present = keyframe;
            vp9.width[0] = width;
            vp9.height[0] = height;
            if (keyframe) {
                vp9.gof.SetGofInfoVP9(webrtc::kTemporalStructureMode1);
            }
            vp9.num_ref_pics = keyframe ? 0 : 1;
            vp9.p_diff[0] = 1;
            break;
        }
        default:
            break;
        }
        return info;
    }
} // wrtc::video_factory
