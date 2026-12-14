//
// Created by Lauren on 02/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <array>
#include <initializer_list>
#include <map>
#include <mutex>
#include <optional>
#include <string>
#include <vector>
#include <wrtc/video_factory/ffmpeg/hardware_adapter.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
}

namespace ffmpeg {

    class HardwareDevice {
        static constexpr std::array kDevicePriority = {
            AV_HWDEVICE_TYPE_CUDA,
            AV_HWDEVICE_TYPE_AMF,
            AV_HWDEVICE_TYPE_VIDEOTOOLBOX,
            AV_HWDEVICE_TYPE_D3D12VA,
            AV_HWDEVICE_TYPE_D3D11VA,
            AV_HWDEVICE_TYPE_VAAPI,
            AV_HWDEVICE_TYPE_VDPAU,
        };
        static constexpr int kMaxAdapters = 8;

        static bool loadable(std::initializer_list<const char*> libraries);

        static bool superseded(AVHWDeviceType type);

        static bool libraries_available(AVHWDeviceType type);

        static size_t priority(AVHWDeviceType type);

        static bool available(AVHWDeviceType type);

        static std::mutex& devices_mutex();

        static std::map<HardwareAdapter, AVBufferRef*>& devices();

        static std::vector<std::string> render_nodes();

        static bool exists(const HardwareAdapter& adapter);

        static int open(AVBufferRef** device, const HardwareAdapter& adapter);

    public:
        static int create(AVBufferRef** device, AVHWDeviceType type, const std::optional<HardwareAdapter>& adapter = std::nullopt);

        static void collect();

        static std::vector<HardwareAdapter> adapters();

        static std::vector<const AVCodecHWConfig*> configs(const AVCodec* codec, int methods, const std::optional<HardwareAdapter>& adapter = std::nullopt);

        static size_t priority(const AVCodec* codec);

        static bool usable(const AVCodec* codec);
    };

} // ffmpeg
#endif
