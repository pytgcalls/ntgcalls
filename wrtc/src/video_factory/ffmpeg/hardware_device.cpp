//
// Created by Lauren on 02/12/26.
//

#ifndef IS_ANDROID
#include <wrtc/video_factory/ffmpeg/hardware_device.hpp>
#ifdef IS_LINUX
#include <dlfcn.h>
#endif

namespace ffmpeg {
    bool HardwareDevice::loadable(const std::initializer_list<const char*> libraries) {
#ifdef IS_LINUX
        for (const auto* library : libraries) {
            if (!dlopen(library, RTLD_NOW | RTLD_GLOBAL)) {
                return false;
            }
        }
#endif
        return true;
    }

    bool HardwareDevice::libraries_available(const AVHWDeviceType type) {
        switch (type) {
        case AV_HWDEVICE_TYPE_VAAPI:
            return loadable({"libva.so.2", "libva-drm.so.2"});
        case AV_HWDEVICE_TYPE_VDPAU:
            return loadable({"libvdpau.so.1"});
        default:
            return true;
        }
    }

    int HardwareDevice::create(AVBufferRef** device, const AVHWDeviceType type) {
        if (!libraries_available(type)) {
            return AVERROR(ENOSYS);
        }
        return av_hwdevice_ctx_create(device, type, nullptr, nullptr, 0);
    }
} // ffmpeg
#endif
