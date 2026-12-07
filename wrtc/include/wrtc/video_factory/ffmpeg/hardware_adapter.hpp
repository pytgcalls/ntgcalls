//
// Created by Lauren on 07/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <optional>
#include <string>
extern "C" {
#include <libavutil/hwcontext.h>
}

namespace ffmpeg {

    struct HardwareAdapter {
        AVHWDeviceType type = AV_HWDEVICE_TYPE_NONE;
        int index = 0;

        [[nodiscard]] std::string id() const;

        static std::optional<HardwareAdapter> parse(const std::optional<std::string>& id);

        bool operator<(const HardwareAdapter& rhs) const;
    };

} // ffmpeg
#endif
