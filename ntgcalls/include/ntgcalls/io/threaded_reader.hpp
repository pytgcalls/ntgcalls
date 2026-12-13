//
// Created by Lauren on 28/09/24.
//

#pragma once

#include <condition_variable>
#include <deque>
#include <ntgcalls/io/base_reader.hpp>
#include <ntgcalls/io/threaded_io.hpp>
#include <ntgcalls/media/containers/byte_source.hpp>
#include <wrtc/utils/sync_helper.hpp>

namespace ntgcalls::io {

    class ThreadedReader: public BaseReader, public ThreadedIO, public wrtc::utils::SyncHelper, public media::containers::ByteSource {
    protected:
        struct Chunk {
            bytes::unique_binary data;
            size_t size;
            std::chrono::nanoseconds duration;
            wrtc::models::FrameData frame_data;
        };

        virtual std::vector<Chunk> read_frames(std::chrono::nanoseconds duration) = 0;

    private:
        static constexpr size_t kReadAheadBytes = 32 * 1024 * 1024;
        const size_t buffer_count_;
        std::deque<std::vector<Chunk>> buffers_;
        size_t buffered_bytes_ = 0;
        bool ended_ = false;
        std::condition_variable cv_;
        std::mutex mtx_;

        void read_loop();

        void deliver_loop();

    public:
        bytes::unique_binary read(int64_t size) override = 0;

        size_t read_some(uint8_t* data, size_t size) override;

        std::optional<int64_t> seek(int64_t offset, int whence) override;

        static constexpr auto kBufferDuration = std::chrono::milliseconds(100);

        explicit ThreadedReader(media::BaseSink* sink, size_t buffer_count = 2);

        void open() override;

        void close();

        bool set_enabled(bool enable) override;
    };

} // ntgcalls::io
