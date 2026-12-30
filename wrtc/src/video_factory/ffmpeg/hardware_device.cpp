//
// Created by Lauren on 02/12/26.
//

#ifndef IS_ANDROID
#include <algorithm>
#include <wrtc/video_factory/ffmpeg/cuda_devices.hpp>
#include <wrtc/video_factory/ffmpeg/dxgi_adapters.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_device.hpp>
#ifdef IS_LINUX
#include <dlfcn.h>
#include <filesystem>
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

    bool HardwareDevice::superseded(const AVHWDeviceType type) {
        if (type != AV_HWDEVICE_TYPE_VDPAU) {
            return false;
        }
        return std::ranges::any_of(kDevicePriority, [](const AVHWDeviceType other) {
            return other != AV_HWDEVICE_TYPE_VDPAU && available(other);
        });
    }

    bool HardwareDevice::available(const AVHWDeviceType type) {
        if (priority(type) == kDevicePriority.size() || superseded(type)) {
            return false;
        }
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

    std::vector<const AVCodecHWConfig*> HardwareDevice::configs(const AVCodec* codec, const int methods, const std::optional<HardwareAdapter>& adapter) {
        std::vector<const AVCodecHWConfig*> result;
        for (int i = 0; const AVCodecHWConfig* config = avcodec_get_hw_config(codec, i); i++) {
            if (config->methods & methods && (adapter ? adapter->type == config->device_type : available(config->device_type))) {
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

    std::map<HardwareAdapter, AVBufferRef*>& HardwareDevice::devices() {
        static auto* shared = new std::map<HardwareAdapter, AVBufferRef*>;
        return *shared;
    }

    std::vector<std::string> HardwareDevice::render_nodes() {
        std::vector<std::string> nodes;
#ifdef IS_LINUX
        for (std::error_code error; const auto& entry : std::filesystem::directory_iterator("/dev/dri", error)) {
            if (entry.path().filename().string().starts_with("renderD")) {
                nodes.push_back(entry.path().string());
            }
        }
        std::ranges::sort(nodes);
#endif
        return nodes;
    }

    bool HardwareDevice::exists(const HardwareAdapter& adapter) {
        if (adapter.index == 0) {
            return true;
        }
        switch (adapter.type) {
#ifdef IS_WINDOWS
        case AV_HWDEVICE_TYPE_D3D11VA:
        case AV_HWDEVICE_TYPE_D3D12VA:
        case AV_HWDEVICE_TYPE_AMF: {
            const auto names = DxgiAdapters::names();
            return static_cast<size_t>(adapter.index) < names.size() && names[adapter.index];
        }
#endif
        case AV_HWDEVICE_TYPE_VAAPI:
            return static_cast<size_t>(adapter.index) < render_nodes().size();
        case AV_HWDEVICE_TYPE_CUDA:
            return static_cast<size_t>(adapter.index) < CudaDevices::names().size();
        default:
            return false;
        }
    }

    int HardwareDevice::open(AVBufferRef** device, const HardwareAdapter& adapter) {
        if (!exists(adapter)) {
            return AVERROR(ENODEV);
        }
        if (adapter.index == 0) {
            return av_hwdevice_ctx_create(device, adapter.type, nullptr, nullptr, 0);
        }
        switch (adapter.type) {
        case AV_HWDEVICE_TYPE_CUDA:
        case AV_HWDEVICE_TYPE_D3D11VA:
        case AV_HWDEVICE_TYPE_D3D12VA:
            return av_hwdevice_ctx_create(device, adapter.type, std::to_string(adapter.index).c_str(), nullptr, 0);
        case AV_HWDEVICE_TYPE_VAAPI:
            return av_hwdevice_ctx_create(device, adapter.type, render_nodes()[adapter.index].c_str(), nullptr, 0);
        case AV_HWDEVICE_TYPE_AMF: {
            AVBufferRef* d3d11 = nullptr;
            if (const int result = open(&d3d11, {.type = AV_HWDEVICE_TYPE_D3D11VA, .index = adapter.index}); result < 0) {
                return result;
            }
            const int result = av_hwdevice_ctx_create_derived(device, adapter.type, d3d11, 0);
            av_buffer_unref(&d3d11);
            return result;
        }
        default:
            return AVERROR(ENODEV);
        }
    }

    int HardwareDevice::create(AVBufferRef** device, const AVHWDeviceType type, const std::optional<HardwareAdapter>& adapter) {
        const HardwareAdapter key = adapter && adapter->type == type ? *adapter : HardwareAdapter{.type = type};
        const std::lock_guard lock(devices_mutex());
        auto& shared = devices();
        if (const auto it = shared.find(key); it == shared.end()) {
            if (!libraries_available(type)) {
                return AVERROR(ENOSYS);
            }
            AVBufferRef* created = nullptr;
            if (const int result = open(&created, key); result < 0) {
                return result;
            }
            shared[key] = created;
        }
        *device = av_buffer_ref(shared[key]);
        return *device ? 0 : AVERROR(ENOMEM);
    }

    std::vector<HardwareAdapter> HardwareDevice::adapters() {
        std::vector<HardwareAdapter> result;
        for (const AVHWDeviceType type : kDevicePriority) {
            if (superseded(type)) {
                continue;
            }
            for (HardwareAdapter adapter{.type = type}; adapter.index < kMaxAdapters && exists(adapter); adapter.index++) {
                AVBufferRef* device = nullptr;
                if (create(&device, type, adapter) < 0) {
                    continue;
                }
                av_buffer_unref(&device);
                result.push_back(adapter);
            }
        }
        return result;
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
