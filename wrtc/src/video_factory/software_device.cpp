//
// Created by Lauren on 07/12/26.
//

#include <algorithm>
#include <fstream>
#include <absl/strings/match.h>
#include <api/video_codecs/video_codec.h>
#include <wrtc/models/video_acceleration.hpp>
#include <wrtc/video_factory/software_device.hpp>
#ifdef IS_WINDOWS
#include <windows.h>
#endif
#ifdef IS_MACOS
#include <sys/sysctl.h>
#endif
#ifdef IS_ANDROID
#include <sys/system_properties.h>
#endif

namespace wrtc::video_factory {
    std::optional<std::string> SoftwareDevice::name() {
        std::string name;
#ifdef IS_MACOS
        size_t size = 0;
        if (sysctlbyname("machdep.cpu.brand_string", nullptr, &size, nullptr, 0) != 0 || size == 0) {
            return std::nullopt;
        }
        name.resize(size);
        if (sysctlbyname("machdep.cpu.brand_string", name.data(), &size, nullptr, 0) != 0) {
            return std::nullopt;
        }
        name.resize(name.find('\0'));
#elif defined(IS_WINDOWS)
        DWORD size = 0;
        if (RegGetValueA(HKEY_LOCAL_MACHINE, R"(HARDWARE\DESCRIPTION\System\CentralProcessor\0)", "ProcessorNameString", RRF_RT_REG_SZ, nullptr, nullptr, &size) != ERROR_SUCCESS || size == 0) {
            return std::nullopt;
        }
        name.resize(size);
        if (RegGetValueA(HKEY_LOCAL_MACHINE, R"(HARDWARE\DESCRIPTION\System\CentralProcessor\0)", "ProcessorNameString", RRF_RT_REG_SZ, nullptr, name.data(), &size) != ERROR_SUCCESS) {
            return std::nullopt;
        }
        name.resize(name.find('\0'));
#elif defined(IS_ANDROID)
        char manufacturer[PROP_VALUE_MAX] = {};
        char model[PROP_VALUE_MAX] = {};
        __system_property_get("ro.soc.manufacturer", manufacturer);
        __system_property_get("ro.soc.model", model);
        if (model[0] == '\0') {
            __system_property_get("ro.board.platform", model);
        }
        name = manufacturer[0] != '\0' && model[0] != '\0' ? std::string(manufacturer) + " " + model : model;
#elif defined(IS_LINUX)
        std::ifstream cpuinfo("/proc/cpuinfo");
        for (std::string line; std::getline(cpuinfo, line);) {
            if (line.starts_with("model name")) {
                if (const size_t colon = line.find(':'); colon != std::string::npos) {
                    name = line.substr(colon + 1);
                }
                break;
            }
        }
#endif
        const size_t start = name.find_first_not_of(" \t");
        if (start == std::string::npos) {
            return std::nullopt;
        }
        return name.substr(start, name.find_last_not_of(" \t") - start + 1);
    }

    std::vector<std::string> SoftwareDevice::codec_names(const std::vector<webrtc::SdpVideoFormat>& formats) {
        std::vector<std::string> names;
        for (const auto codec_type : kCodecs) {
            std::string name = webrtc::CodecTypeToPayloadString(codec_type);
            if (std::ranges::any_of(formats, [&name](const webrtc::SdpVideoFormat& format) { return absl::EqualsIgnoreCase(format.name, name); })) {
                names.push_back(std::move(name));
            }
        }
        return names;
    }

    models::GpuInfo SoftwareDevice::info(const std::vector<webrtc::SdpVideoFormat>& decoders, const std::vector<webrtc::SdpVideoFormat>& encoders) {
        return {
            .id = models::VideoAcceleration::kSoftware,
            .name = name().value_or("CPU"),
            .decoders = codec_names(decoders),
            .encoders = codec_names(encoders),
            .is_software = true,
        };
    }
} // wrtc::video_factory
