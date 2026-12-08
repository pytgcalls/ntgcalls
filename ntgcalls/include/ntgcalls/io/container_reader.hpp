//
// Created by Lauren on 26/11/26.
//

#pragma once

#include <ntgcalls/exceptions.hpp>
#include <ntgcalls/io/threaded_reader.hpp>
#include <ntgcalls/media/containers/demuxer.hpp>
#include <ntgcalls/media/video_sink.hpp>
#include <rtc_base/logging.h>

namespace ntgcalls::io {

    template<std::derived_from<media::containers::Demuxer> Demuxer>
    class ContainerReader: public ThreadedReader {
        static constexpr size_t kDefaultBufferCount = 2;
        static constexpr size_t kVideoBufferCount = 12;

        Demuxer demuxer_;

        static size_t buffer_count(media::BaseSink* sink) {
            return dynamic_cast<media::VideoSink*>(sink) ? kVideoBufferCount : kDefaultBufferCount;
        }

        static Demuxer create_demuxer(media::BaseSink* sink) {
            if constexpr (std::constructible_from<Demuxer, media::BaseSink*>) {
                return Demuxer(sink);
            } else {
                return Demuxer();
            }
        }

        std::optional<media::containers::DemuxedFrame> pending_;
        std::chrono::nanoseconds last_duration_{0};
        bool eof_ = false;

        std::optional<media::containers::DemuxedFrame> next_frame() {
            if (eof_) {
                return std::nullopt;
            }
            try {
                if (auto frame = demuxer_.next(*this)) {
                    return frame;
                }
            } catch (const EOFError&) {
                RTC_LOG(LS_VERBOSE) << "Reached end of the container source";
            }
            eof_ = true;
            return std::nullopt;
        }

        std::chrono::nanoseconds frame_duration(const media::containers::DemuxedFrame& current, const std::optional<media::containers::DemuxedFrame>& following) const {
            std::chrono::nanoseconds duration;
            if (current.timestamp && following && following->timestamp) {
                duration = std::chrono::nanoseconds(*following->timestamp - *current.timestamp);
            } else if (current.duration) {
                duration = *current.duration;
            } else {
                duration = last_duration_;
            }
            return duration > std::chrono::nanoseconds::zero() ? duration : sink_->frame_time();
        }

    protected:
        std::vector<Chunk> read_frames(const std::chrono::nanoseconds duration) override {
            std::vector<Chunk> frames;
            std::chrono::nanoseconds total{0};
            if (!pending_) {
                pending_ = next_frame();
            }
            while (pending_ && total < duration) {
                auto current = std::move(*pending_);
                pending_ = next_frame();
                const auto current_duration = frame_duration(current, pending_);
                last_duration_ = current_duration;
                frames.push_back({.data = std::move(current.data), .size = current.size, .duration = current_duration, .frame_data = current.frame_data});
                total += current_duration;
            }
            if (frames.empty()) {
                RTC_LOG(LS_WARNING) << "Reached end of the container stream";
                throw EOFError("Reached end of the container stream");
            }
            return frames;
        }

    public:
        explicit ContainerReader(media::BaseSink* sink): BaseIO(sink), ThreadedReader(sink, buffer_count(sink)), demuxer_(create_demuxer(sink)) {}

        void prepare() {
            pending_ = next_frame();
        }
    };

} // ntgcalls::io
