//
// Created by Lauren on 27/11/26.
//

#include <ntgcalls/signaling/sctp_timers.hpp>

namespace ntgcalls::signaling {
    SctpTimers SctpTimers::from_custom_parameters(const wrtc::utils::json& custom_parameters) {
        SctpTimers timers;
        if (!custom_parameters.is_object()) {
            return timers;
        }
        apply_override(custom_parameters, "network_sctp_t1_init_ms", timers.t1_init);
        apply_override(custom_parameters, "network_sctp_t1_cookie_ms", timers.t1_cookie);
        apply_override(custom_parameters, "network_sctp_max_backoff_ms", timers.max_backoff);
        return timers;
    }

    void SctpTimers::apply_override(const wrtc::utils::json& custom_parameters, const std::string& name, std::chrono::milliseconds& timer) {
        if (!custom_parameters.contains(name)) {
            return;
        }
        const auto value = custom_parameters[name];
        if (!value.is_number()) {
            return;
        }
        double number;
        try {
            number = value.get<double>();
        } catch (const wrtc::utils::json::exception&) {
            number = static_cast<double>(value.get<int64_t>());
        }
        if (number >= 1 && number <= static_cast<double>(kMaxTimer.count())) {
            timer = std::chrono::milliseconds(static_cast<int64_t>(number));
        }
    }
} // ntgcalls::signaling
