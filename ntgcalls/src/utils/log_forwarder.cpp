//
// Created by Lauren on 15/12/26.
//

#include <ntgcalls/utils/log_forwarder.hpp>
#include <ntgcalls/utils/log_sink_impl.hpp>

namespace ntgcalls::utils {
    void LogForwarder::OnLogMessage(const webrtc::LogLineRef& line) {
        const std::lock_guard lock(mutex_);
        if (sink_) {
            sink_->post(line);
        }
    }

    void LogForwarder::set_sink(const utils::LogSink* sink) {
        const std::lock_guard lock(mutex_);
        sink_ = sink;
    }
} // ntgcalls::utils
