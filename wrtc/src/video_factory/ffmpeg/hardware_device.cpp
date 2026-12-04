//
// Created by Lauren on 02/12/26.
//

#ifndef IS_ANDROID
#include <algorithm>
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

    size_t HardwareDevice::priority(const AVHWDeviceType type) {
        return static_cast<size_t>(std::distance(kDevicePriority.begin(), std::ranges::find(kDevicePriority, type)));
    }

    bool HardwareDevice::available(const AVHWDeviceType type) {
        static std::mutex mutex;
        static std::map<AVHWDeviceType, bool> found;
        const std::lock_guard lock(mutex);
        if (const auto it = found.find(type); it != found.end()) {
            return it->second;
        }
        AVBufferRef* device = nullptr;
        const bool result = create(&device, type) >= 0;
        av_buffer_unref(&device);
        collect();
        return found[type] = result;
    }

    std::vector<const AVCodecHWConfig*> HardwareDevice::configs(const AVCodec* codec, const int methods) {
        std::vector<const AVCodecHWConfig*> result;
        for (int i = 0; const AVCodecHWConfig* config = avcodec_get_hw_config(codec, i); i++) {
            if (config->methods & methods && available(config->device_type)) {
                result.push_back(config);
            }
        }
        std::ranges::stable_sort(result, {}, [](const AVCodecHWConfig* config) {
            return priority(config->device_type);
        });
        return result;
    }

    size_t HardwareDevice::priority(const AVCodec* codec) {
        const auto found = configs(codec, AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX | AV_CODEC_HW_CONFIG_METHOD_HW_FRAMES_CTX);
        return found.empty() ? kDevicePriority.size() : priority(found.front()->device_type);
    }

    bool HardwareDevice::usable(const AVCodec* codec) {
        return !configs(codec, AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX | AV_CODEC_HW_CONFIG_METHOD_HW_FRAMES_CTX).empty();
    }

    std::mutex& HardwareDevice::devices_mutex() {
        static auto* mutex = new std::mutex;
        return *mutex;
    }

    std::map<AVHWDeviceType, AVBufferRef*>& HardwareDevice::devices() {
        static auto* shared = new std::map<AVHWDeviceType, AVBufferRef*>;
        return *shared;
    }

    int HardwareDevice::create(AVBufferRef** device, const AVHWDeviceType type) {
        const std::lock_guard lock(devices_mutex());
        auto& shared = devices();
        if (const auto it = shared.find(type); it == shared.end()) {
            if (!libraries_available(type)) {
                return AVERROR(ENOSYS);
            }
            AVBufferRef* created = nullptr;
            if (const int result = av_hwdevice_ctx_create(&created, type, nullptr, nullptr, 0); result < 0) {
                return result;
            }
            shared[type] = created;
        }
        *device = av_buffer_ref(shared[type]);
        return *device ? 0 : AVERROR(ENOMEM);
    }

    void HardwareDevice::collect() {
        const std::lock_guard lock(devices_mutex());
        std::erase_if(devices(), [](auto& entry) {
            if (av_buffer_get_ref_count(entry.second) > 1) {
                return false;
            }
            av_buffer_unref(&entry.second);
            return true;
        });
    }
} // ffmpeg
#endif
