//
// Python binding support -- generated bindings only, not part of the core lib.
//
// C++ threads take the GIL to run logs and callbacks. A thread that asks for
// the GIL once the interpreter is finalizing hangs or crashes, and the C++
// teardown at exit may wait for it, so an atexit hook closes the bridge and
// drains the calls in flight while the interpreter is still up.
//
#pragma once
#include <condition_variable>
#include <mutex>
#include <pybind11/pybind11.h>

#if PY_VERSION_HEX < 0x030D0000
#define Py_IsFinalizing _Py_IsFinalizing
#endif

namespace py = pybind11;

namespace ntgcalls::support {
    class PythonBridge {
        bool closed_ = false;
        int in_flight_ = 0;
        std::mutex mutex_;
        std::condition_variable idle_;

    public:
        class Guard {
            PythonBridge& bridge_;

        public:
            explicit Guard(PythonBridge& bridge): bridge_(bridge) {}

            ~Guard() {
                bridge_.leave();
            }
        };

        static PythonBridge& instance() {
            static auto* bridge = new PythonBridge();
            return *bridge;
        }

        bool enter() {
            const std::lock_guard lock(mutex_);
            if (closed_) {
                return false;
            }
            ++in_flight_;
            return true;
        }

        void leave() {
            {
                const std::lock_guard lock(mutex_);
                --in_flight_;
            }
            idle_.notify_all();
        }

        static void close() {
            auto& bridge = instance();
            {
                const std::lock_guard lock(bridge.mutex_);
                bridge.closed_ = true;
            }
            const py::gil_scoped_release release;
            std::unique_lock lock(bridge.mutex_);
            bridge.idle_.wait(lock, [&bridge] {
                return bridge.in_flight_ == 0;
            });
        }
    };
} // ntgcalls::support
