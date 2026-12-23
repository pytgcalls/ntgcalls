//
// Created by Lauren on 26/03/24.
//

#pragma once
#include <atomic>
#include <limits>
#include <optional>
#include <api/ref_count.h>
#include <rtc_base/logging.h>
#include <ntgcalls/utils/log_forwarder.hpp>
#include <wrtc/utils/safe_thread.hpp>
#include <wrtc/utils/synchronized_callback.hpp>

namespace ntgcalls::utils {

    class LogSink: public webrtc::RefCountInterface {
    public:
        enum class Level {
            Debug = 1 << 0,
            Info = 1 << 1,
            Warning = 1 << 2,
            Error = 1 << 3,
            Unknown = -1
        };

        enum class Source {
            WebRTC = 1 << 0,
            Self = 1 << 1
        };

        struct LogMessage {
            Level level;
            Source source;
            std::string file;
            uint32_t line;
            std::string message;
        };

        static void register_logger(std::function<void(LogMessage)> callback);

        static void set_min_level(Source source, std::optional<Level> level);

        explicit LogSink();

        ~LogSink() override;

        void post(const webrtc::LogLineRef& line) const;

        static void get_or_create();

        static void un_ref();

    private:
#ifdef DEBUG
        static constexpr auto kDebugSeverity = webrtc::LS_VERBOSE;
#else
        static constexpr auto kDebugSeverity = webrtc::LS_INFO;
#endif

        static constexpr auto kDisabledLevel = std::numeric_limits<int>::max();

        static std::atomic<int>& min_level(Source source);

        static Level parse_severity(webrtc::LoggingSeverity severity);

        static LogForwarder* install();

        static void forward_to(const LogSink* sink);

        static LogForwarder* const kForwarder;
        static webrtc::scoped_refptr<LogSink> instance_;
        static std::mutex mutex_;
        static uint32_t references_;
        static std::atomic<int> min_webrtc_level_;
        static std::atomic<int> min_self_level_;
        static wrtc::utils::synchronized_callback<void(LogMessage)> on_log_message_;
        std::unique_ptr<wrtc::utils::SafeThread> thread_;
    };

} // ntgcalls::utils
