//
// Created by Lauren on 02/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <array>
#include <initializer_list>
#include <map>
#include <mutex>
#include <vector>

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

        static bool loadable(std::initializer_list<const char*> libraries);

        static bool libraries_available(AVHWDeviceType type);

        static size_t priority(AVHWDeviceType type);

        static bool available(AVHWDeviceType type);

        static std::mutex& devices_mutex();

        static std::map<AVHWDeviceType, AVBufferRef*>& devices();

    public:
        static int create(AVBufferRef** device, AVHWDeviceType type);

        static void collect();

        static std::vector<const AVCodecHWConfig*> configs(const AVCodec* codec, int methods);

        static size_t priority(const AVCodec* codec);

        static bool usable(const AVCodec* codec);
    };

} // ffmpeg
#endif
