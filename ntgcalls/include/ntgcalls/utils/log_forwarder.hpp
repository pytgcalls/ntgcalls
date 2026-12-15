//
// Created by Lauren on 15/12/26.
//

#pragma once
#include <mutex>
#include <rtc_base/logging.h>

namespace ntgcalls::utils {
    class LogSink;

    class LogForwarder final: public webrtc::LogSink {
    public:
        void OnLogMessage(const webrtc::LogLineRef& line) override;

        void set_sink(const utils::LogSink* sink);

    private:
        std::mutex mutex_;
        const utils::LogSink* sink_ = nullptr;
    };

} // ntgcalls::utils
