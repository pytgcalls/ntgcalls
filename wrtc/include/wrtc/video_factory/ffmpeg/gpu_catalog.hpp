//
// Created by Lauren on 07/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <optional>
#include <string>
#include <vector>
#include <memory>
#include <api/video/video_codec_type.h>
#include <wrtc/models/gpu_info.hpp>
#include <wrtc/video_factory/ffmpeg/av_buffer_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_adapter.hpp>
#include <api/video_codecs/sdp_video_format.h>

namespace ffmpeg {

    class GpuCatalog {
        static std::unique_ptr<AVBufferRef, AVBufferDeleter> device(const HardwareAdapter& adapter);

        static std::optional<std::string> name(const HardwareAdapter& adapter);

        static std::optional<std::string> vaapi_name(const HardwareAdapter& adapter);

        template <typename Config>
        static std::vector<webrtc::SdpVideoFormat> formats(const std::vector<Config>& configs);

        static wrtc::models::GpuInfo software();

        static bool decodes(const HardwareAdapter& adapter, webrtc::VideoCodecType codec_type);

        static bool vaapi_decodes(const HardwareAdapter& adapter, webrtc::VideoCodecType codec_type);

        static bool videotoolbox_decodes(webrtc::VideoCodecType codec_type);

    public:
        static std::vector<wrtc::models::GpuInfo> list();
    };

} // ffmpeg
#endif
