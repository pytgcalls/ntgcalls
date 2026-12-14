//
// Created by Lauren on 07/12/26.
//

#ifndef IS_ANDROID
#include <charconv>
#include <tuple>
#include <rtc_base/logging.h>
#include <wrtc/models/video_acceleration.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_adapter.hpp>

namespace ffmpeg {
    std::string HardwareAdapter::id() const {
        return std::string(av_hwdevice_get_type_name(type)) + ":" + std::to_string(index);
    }

    std::optional<HardwareAdapter> HardwareAdapter::parse(const std::optional<std::string>& id) {
        if (!id || *id == wrtc::models::VideoAcceleration::kSoftware) {
            return std::nullopt;
        }
        HardwareAdapter adapter;
        if (const size_t separator = id->rfind(':'); separator != std::string::npos) {
            adapter.type = av_hwdevice_find_type_by_name(id->substr(0, separator).c_str());
            const char* begin = id->data() + separator + 1;
            const char* end = id->data() + id->size();
            if (const auto [last, error] = std::from_chars(begin, end, adapter.index); error != std::errc() || last != end || adapter.index < 0) {
                adapter.type = AV_HWDEVICE_TYPE_NONE;
            }
        }
        if (adapter.type == AV_HWDEVICE_TYPE_NONE) {
            RTC_LOG(LS_WARNING) << "Unknown GPU " << *id << ", choosing one automatically";
            return std::nullopt;
        }
        return adapter;
    }

    bool HardwareAdapter::operator<(const HardwareAdapter& rhs) const {
        return std::tie(type, index) < std::tie(rhs.type, rhs.index);
    }
} // ffmpeg
#endif
