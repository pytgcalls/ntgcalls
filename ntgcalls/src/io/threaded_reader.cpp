//
// Created by Lauren on 28/09/24.
//

#include <algorithm>
#include <cstring>
#include <ntgcalls/exceptions.hpp>
#include <ntgcalls/io/threaded_reader.hpp>

namespace ntgcalls::io {
    ThreadedReader::ThreadedReader(media::BaseSink* sink, const size_t buffer_count): BaseIO(sink), BaseReader(sink), ThreadedIO(sink), SyncHelper(sink->frame_time()), buffer_count_(buffer_count) {}

    void ThreadedReader::close() {
        {
            const std::lock_guard lock(mtx_);
            data_callback_ = nullptr;
            eof_callback_ = nullptr;
            running_ = false;
            cv_.notify_all();
        }
        join();
    }

    void ThreadedReader::open() {
        if (running_) return;
        buffers_.clear();
        buffered_bytes_ = 0;
        ended_ = false;
        running_ = true;
        spawn([this] { read_loop(); }, "ReaderRead");
        spawn([this] { deliver_loop(); }, "ReaderPace");
    }

    void ThreadedReader::read_loop() {
        while (running_) {
            {
                std::unique_lock lock(mtx_);
                cv_.wait(lock, [this] {
                    return !running_ || (buffers_.size() < buffer_count_ && (buffers_.size() < 2 || buffered_bytes_ < kReadAheadBytes));
                });
                if (!running_) return;
            }
            try {
                auto frames = read_frames(kBufferDuration);
                const std::lock_guard lock(mtx_);
                for (const auto& frame : frames) {
                    buffered_bytes_ += frame.size;
                }
                buffers_.push_back(std::move(frames));
            } catch (const EOFError&) {
                const std::lock_guard lock(mtx_);
                ended_ = true;
                cv_.notify_one();
                return;
            } catch (...) {
                const std::lock_guard lock(mtx_);
                running_ = false;
                cv_.notify_one();
                return;
            }
            cv_.notify_one();
        }
    }

    void ThreadedReader::deliver_loop() {
        bool first = true;
        while (running_) {
            std::vector<Chunk> frames;
            {
                std::unique_lock lock(mtx_);
                cv_.wait(lock, [this] {
                    return !running_ || (buffers_.empty() ? ended_ : status_.load());
                });
                if (!running_ || buffers_.empty()) break;
                frames = std::move(buffers_.front());
            }
            if (first) {
                synchronize_time();
                first = false;
            }
            size_t bytes = 0;
            for (auto& [chunk, size, duration, frame_data] : frames) {
                if (!running_) break;
                bytes += size;
                data_callback_(std::move(chunk), size, frame_data);
                wait_next_frame(duration);
            }
            {
                const std::lock_guard lock(mtx_);
                buffers_.pop_front();
                buffered_bytes_ -= bytes;
            }
            cv_.notify_one();
        }
        (void) eof_callback_();
    }

    bool ThreadedReader::set_enabled(const bool enable) {
        const std::lock_guard lock(mtx_);
        const auto res = BaseReader::set_enabled(enable);
        cv_.notify_all();
        return res;
    }

    size_t ThreadedReader::read_some(uint8_t* data, const size_t size) {
        try {
            const auto chunk = read(static_cast<int64_t>(size));
            std::memcpy(data, chunk.get(), size);
            return size;
        } catch (const EOFError&) {
            return 0;
        }
    }

    std::optional<int64_t> ThreadedReader::seek(int64_t, int) {
        return std::nullopt;
    }
} // ntgcalls::io
