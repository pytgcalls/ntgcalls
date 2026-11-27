//
// Created by Lauren on 27/11/26.
//

#pragma once

#include <chrono>
#include <string>
#include <wrtc/utils/json.hpp>

namespace ntgcalls::signaling {

    struct SctpTimers {
        static constexpr std::chrono::milliseconds kMaxTimer{60000};

        std::chrono::milliseconds t1_init{400};
        std::chrono::milliseconds t1_cookie{400};
        std::chrono::milliseconds max_backoff{750};

        static SctpTimers from_custom_parameters(const wrtc::utils::json& custom_parameters);

    private:
        static void apply_override(const wrtc::utils::json& custom_parameters, const std::string& name, std::chrono::milliseconds& timer);
    };

} // ntgcalls::signaling
