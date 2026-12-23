//
// Created by Lauren on 26/03/24.
//

#include <ntgcalls/utils/log_sink_impl.hpp>

#include <rtc_base/ref_counted_object.h>

namespace ntgcalls::utils {
    std::mutex LogSink::mutex_{};
    uint32_t LogSink::references_ = 0;
    std::atomic<int> LogSink::min_webrtc_level_{static_cast<int>(Level::Debug)};
    std::atomic<int> LogSink::min_self_level_{static_cast<int>(Level::Debug)};
    wrtc::utils::synchronized_callback<void(LogSink::LogMessage)> LogSink::on_log_message_{};
    webrtc::scoped_refptr<LogSink> LogSink::instance_ = nullptr;
    LogForwarder* const LogSink::kForwarder = install();

    LogSink::LogSink() {
        thread_ = wrtc::utils::SafeThread::Create();
        thread_->SetName("LogSink", nullptr);
        thread_->Start();
    }

    LogSink::~LogSink() {
        forward_to(nullptr);
        thread_->Stop();
        thread_ = nullptr;
        on_log_message_ = nullptr;
    }

    LogSink::Level LogSink::parse_severity(const webrtc::LoggingSeverity severity) {
        switch (severity) {
        case webrtc::LS_VERBOSE:
            return Level::Debug;
        case webrtc::LS_INFO:
            return Level::Info;
        case webrtc::LS_WARNING:
            return Level::Warning;
        case webrtc::LS_ERROR:
            return Level::Error;
        default:
            return Level::Unknown;
        }
    }

    void LogSink::post(const webrtc::LogLineRef& line) const {
        const auto file_name = line.filename();
        const auto dot = file_name.rfind('.');
        if (dot == std::string::npos) {
            return;
        }
        const auto level = parse_severity(line.severity());
        const auto source = file_name.substr(dot + 1) == "cpp" ? Source::Self : Source::WebRTC;
        if (static_cast<int>(level) < min_level(source).load(std::memory_order_relaxed) || !on_log_message_) {
            return;
        }
        auto body = line.message();
        if (const auto end_of_line = body.find('\n'); end_of_line != std::string_view::npos) {
            body = body.substr(0, end_of_line);
        }
        LogMessage message{
            .level = level,
            .source = source,
            .file = std::string(file_name),
            .line = static_cast<uint32_t>(line.line()),
            .message = std::string(body),
        };
        thread_->PostTask([message = std::move(message)] {
            (void) on_log_message_(message);
        });
    }

    void LogSink::register_logger(std::function<void(LogMessage)> callback) {
        on_log_message_ = std::move(callback);
    }

    void LogSink::set_min_level(const Source source, const std::optional<Level> level) {
        min_level(source).store(level ? static_cast<int>(*level) : kDisabledLevel, std::memory_order_relaxed);
    }

    std::atomic<int>& LogSink::min_level(const Source source) {
        return source == Source::Self ? min_self_level_ : min_webrtc_level_;
    }

    LogForwarder* LogSink::install() {
        auto forwarder = std::make_unique<LogForwarder>();
        const auto installed = forwarder.get();
        webrtc::LoggingConfig config;
        config.set_min_severity(webrtc::LS_VERBOSE);
        config.set_debug_severity(kDebugSeverity);
        config.set_log_to_stderr(false);
        config.AddSink(std::move(forwarder));
        if (!webrtc::InitializeLogging(std::move(config))) {
            return nullptr;
        }
        return installed;
    }

    void LogSink::forward_to(const LogSink* sink) {
        if (kForwarder) {
            kForwarder->set_sink(sink);
        }
    }

    void LogSink::get_or_create() {
        const std::lock_guard lock(mutex_);
        ++references_;
        if (references_ == 1) {
            instance_ = webrtc::scoped_refptr<LogSink>(new webrtc::RefCountedObject<LogSink>());
            forward_to(instance_.get());
        }
    }

    void LogSink::un_ref() {
        const std::lock_guard lock(mutex_);
        --references_;
        if (!references_) {
            instance_ = nullptr;
        }
    }
} // ntgcalls::utils
