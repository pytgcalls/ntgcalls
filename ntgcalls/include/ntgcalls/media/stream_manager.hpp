//
// Created by Lauren on 28/09/24.
//

#pragma once

#include <atomic>
#include <condition_variable>
#include <optional>
#include <shared_mutex>
#include <ntgcalls/io/base_reader.hpp>
#include <ntgcalls/io/base_writer.hpp>
#include <ntgcalls/media/base_sink.hpp>
#include <ntgcalls/media/media_description.hpp>
#include <ntgcalls/media/media_state.hpp>
#include <wrtc/interfaces/network_interface.hpp>
#include <wrtc/interfaces/media/tracks/encoded_track_interface.hpp>
#include <wrtc/models/audio_encoding.hpp>
#include <wrtc/models/frame.hpp>
#include <wrtc/models/video_encoding.hpp>
#include <wrtc/utils/safe_thread.hpp>

namespace ntgcalls::media {
    class StreamManager: public std::enable_shared_from_this<StreamManager> {
    public:
        enum Type {
            Audio,
            Video,
        };

        enum Status {
            Active,
            Paused,
            Idling,
        };

        struct CallInfo {
            Status playback, capture;
        };

        enum Mode {
            Capture,
            Playback,
        };

        enum Device {
            Microphone,
            Speaker,
            Camera,
            Screen,
        };

        explicit StreamManager(wrtc::utils::SafeThread& worker_thread);

        void close();

        void enable_video_simulcast(bool enable);

        void set_stream_sources(Mode mode, const MediaDescription& desc = MediaDescription());

        void optimize_sources(wrtc::interfaces::NetworkInterface* pc);

        MediaState get_state();

        void detach();

        bool pause();

        bool resume();

        bool mute();

        bool unmute();

        uint64_t time(Mode mode);

        Status status(Mode mode);

        void on_stream_end(const std::function<void(Type, Device)>& callback);

        void on_upgrade(const std::function<void(MediaState)>& callback);

        void add_track(Mode mode, Device device, wrtc::interfaces::NetworkInterface* pc);

        void start();

        bool has_device(Mode mode, Device device);

        bool has_readers();

        void on_frames(const std::function<void(Mode, Device, const std::vector<wrtc::models::Frame>&)>& callback);

        void send_external_frame(Device device, const bytes::binary& data, const wrtc::models::FrameData& frame_data);

    private:
        using StreamId = std::pair<Mode, Device>;
        static constexpr auto kReaderSyncTimeout = std::chrono::seconds(10);
        static constexpr double kFullHdPixels = 1920.0 * 1080.0;
        static constexpr double kMinBitrateFps = 30.0;
        static constexpr double kBitsPerPixel = 0.04;
        static constexpr uint32_t kMinUhdBitrate = 10000000;
        static constexpr uint32_t kMaxUhdBitrate = 20000000;

        wrtc::utils::SafeThread& worker_thread_;
        bool initialized_ = false, resume_on_reconnect_ = false, detached_ = false;
        std::atomic_bool video_simulcast_ = true;
        std::atomic_bool closed_ = false;
        std::map<StreamId, std::shared_ptr<BaseSink>> streams_;
        std::map<StreamId, std::unique_ptr<wrtc::interfaces::media::tracks::MediaTrackInterface>> tracks_;
        std::map<Device, std::unique_ptr<io::BaseReader>> readers_;
        std::vector<std::pair<Device, std::unique_ptr<io::BaseReader>>> removed_readers_;
        std::map<Device, std::unique_ptr<io::BaseWriter>> writers_;
        std::shared_mutex writers_mutex_;
        std::set<Device> external_writers_;
        std::set<Device> external_readers_;
        std::vector<Device> deferred_readers_;
        std::mutex sync_mutex_;
        std::condition_variable sync_cv_;
        std::set<Device> sync_readers_, cancel_sync_readers_;
        std::mutex mutex_;
        wrtc::utils::synchronized_callback<void(Type, Device)> on_eof_;
        wrtc::utils::synchronized_callback<void(MediaState)> on_change_status_;
        std::mutex state_mutex_;
        std::optional<MediaState> last_state_;
        wrtc::utils::synchronized_callback<void(Mode, Device, std::vector<wrtc::models::Frame>)> frames_callback_;

        enum class ReconfigureReason {
            None,
            SinkConfigChanged,
            ReaderMissing,
            WriterMissing,
            ExternalStateChanged
        };

        template<typename SinkType, typename DescriptionType>
        void maybe_reconfigure_device(Mode mode, Device device, const std::optional<DescriptionType>& desc);

        template<class SinkType, class DescriptionType>
        ReconfigureReason detect_reconfigure_reason(const StreamId& id, const DescriptionType& desc, bool is_external);

        template<typename DescriptionType>
        void handle_capture_config(
            const StreamId& id,
            const DescriptionType& desc,
            ReconfigureReason reason,
            Type stream_type,
            bool is_external
        );

        wrtc::models::AudioEncoding audio_encoding(const StreamId& id, const AudioDescription& description);

        wrtc::models::VideoEncoding video_encoding(const StreamId& id, const VideoDescription& description);

        static std::optional<uint32_t> max_video_bitrate(const VideoDescription& description);

        void update_encoding(const StreamId& id);

        void apply_source_codec(const StreamId& id);

        bool has_external_writer(Device device);

        void send_to_writer(Device device, std::vector<wrtc::models::Frame> frames);

        void remove_writer_source(Device device, int64_t ssrc);

        void replace_writer(Device device, std::unique_ptr<io::BaseWriter> writer);

        void setup_capture_callbacks(
            const StreamId& id,
            Type stream_type,
            bool is_shared
        );

        template<typename DescriptionType>
        void handle_playback_config(
            const StreamId& id,
            const DescriptionType& desc,
            ReconfigureReason reason,
            Type stream_type,
            bool is_external
        );

        void setup_audio_playback_callbacks(
            const StreamId& id,
            bool is_external
        );

        void setup_video_playback_callbacks(
            const StreamId& id,
            bool is_external
        );

        void handle_no_description(Mode mode, Device device);

        void check_upgrade();

        void emit_state_if_changed();

        static bool same_state(const MediaState& a, const MediaState& b);

        bool update_mute(bool is_muted);

        bool update_pause(bool is_paused);

        bool is_paused();

        bool has_device_internal(Mode mode, Device device) const;

        static Type get_stream_type(Device device);

        static std::string device_name(Device device);

        static void warn_ignored_fields(Mode mode, Device device, const AudioDescription& desc);

        static void warn_ignored_fields(Mode mode, Device device, const VideoDescription& desc);

        void remove_reader(Device device);

        static void open_reader(Device device, io::BaseReader* reader);

        void open_deferred_readers();

        void destroy_removed_readers();
    };
} // ntgcalls::media
