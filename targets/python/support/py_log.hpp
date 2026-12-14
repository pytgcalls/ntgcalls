//
// Python binding support -- generated bindings only, not part of the core lib.
//
// The log bridge takes the GIL from the LogSink thread through PythonBridge,
// which an atexit hook closes while the interpreter is still up.
//
#pragma once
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

    inline void forward_log_message(const utils::LogSink::LogMessage& m) {
        auto& bridge = PythonBridge::instance();
        if (Py_IsFinalizing() || !bridge.enter()) {
            return;
        }
        const PythonBridge::Guard guard(bridge);
        const py::gil_scoped_acquire gil;
        try {
            const auto logging = py::module_::import("logging");
            const auto name = m.source == utils::LogSink::Source::Self ? "ntgcalls" : "webrtc";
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
            for (const char* name : {"webrtc", "ntgcalls"}) {
                if (auto logger = logging.attr("getLogger")(name); logger.attr("level").equal(logging.attr("NOTSET"))) {
                    logger.attr("setLevel")(logging.attr("CRITICAL"));
                }
            }
            py::module_::import("atexit").attr("register")(py::cpp_function(&PythonBridge::close));
        }
        utils::LogSink::register_logger(forward_log_message);
    }
} // ntgcalls::support
