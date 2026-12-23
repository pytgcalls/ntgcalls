//
// Python binding support -- generated bindings only, not part of the core lib.
//
// The log bridge takes the GIL from the LogSink thread through PythonBridge,
// which an atexit hook closes while the interpreter is still up.
//
#pragma once
#include <optional>
#include <string>
#include <py_bridge.hpp>
#include <ntgcalls/utils/log_sink_impl.hpp>
#include <pybind11/pybind11.h>

namespace py = pybind11;

namespace ntgcalls::support {
    inline py::object py_log_level(const py::module_& logging, const utils::LogSink::Level level) {
        switch (level) {
        case utils::LogSink::Level::Debug:
            return logging.attr("DEBUG");
        case utils::LogSink::Level::Info:
            return logging.attr("INFO");
        case utils::LogSink::Level::Warning:
            return logging.attr("WARNING");
        case utils::LogSink::Level::Error:
            return logging.attr("ERROR");
        default:
            return logging.attr("NOTSET");
        }
    }

    inline const char* py_logger_name(const utils::LogSink::Source source) {
        return source == utils::LogSink::Source::Self ? "ntgcalls" : "webrtc";
    }

    inline std::optional<utils::LogSink::Level> lowest_enabled_level(const py::module_& logging, const int threshold) {
        using Level = utils::LogSink::Level;
        for (const auto level : {Level::Debug, Level::Info, Level::Warning, Level::Error}) {
            if (py_log_level(logging, level).cast<int>() >= threshold) {
                return level;
            }
        }
        return std::nullopt;
    }

    inline void set_logger_level(const utils::LogSink::Source source, const py::object& level) {
        const auto logging = py::module_::import("logging");
        const auto logger = logging.attr("getLogger")(py_logger_name(source));
        (void) py::type::of(logger).attr("setLevel")(logger, level);
        utils::LogSink::set_min_level(source, lowest_enabled_level(logging, logger.attr("level").cast<int>()));
    }

    inline void watch_logger_level(const py::module_& logging, const utils::LogSink::Source source) {
        const py::object logger = logging.attr("getLogger")(py_logger_name(source));
        const py::object level = logger.attr("level");
        logger.attr("setLevel") = py::cpp_function(
            [source](const py::object& new_level) {
                set_logger_level(source, new_level);
            },
            py::arg("level")
        );
        set_logger_level(source, level.equal(logging.attr("NOTSET")) ? py::object(logging.attr("CRITICAL")) : level);
    }

    inline void forward_log_message(const utils::LogSink::LogMessage& m) {
        auto& bridge = PythonBridge::instance();
        if (Py_IsFinalizing() || !bridge.enter()) {
            return;
        }
        const PythonBridge::Guard guard(bridge);
        const py::gil_scoped_acquire gil;
        try {
            const auto logging = py::module_::import("logging");
            const auto name = py_logger_name(m.source);
            const auto message = m.file + ":" + std::to_string(m.line) + " " + m.message;
            (void) logging.attr("getLogger")(name).attr("log")(py_log_level(logging, m.level), message);
        } catch (py::error_already_set& e) {
            e.discard_as_unraisable("ntgcalls log bridge");
        }
    }

    inline void install_log_bridge() {
        {
            const py::gil_scoped_acquire gil;
            const auto logging = py::module_::import("logging");
            watch_logger_level(logging, utils::LogSink::Source::WebRTC);
            watch_logger_level(logging, utils::LogSink::Source::Self);
            py::module_::import("atexit").attr("register")(py::cpp_function(&PythonBridge::close));
        }
        utils::LogSink::register_logger(forward_log_message);
    }
} // ntgcalls::support
