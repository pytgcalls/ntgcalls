//
// Created by Lauren on 12/08/23.
//

#pragma once

#include <ntgcalls/media/audio_sink.hpp>
#include <ntgcalls/media/base_streamer.hpp>
#include <wrtc/audio_factory/opus/opus_level.hpp>
#include <wrtc/interfaces/media/rtc_audio_source.hpp>
#include <wrtc/utils/encoded/encoded_queue.hpp>

namespace ntgcalls::media {
    class AudioStreamer final: public AudioSink, public BaseStreamer {
        static constexpr size_t kMaxQueuedPackets = 100;

        std::unique_ptr<wrtc::interfaces::media::RTCAudioSource> audio_;
        std::shared_ptr<wrtc::utils::encoded::EncodedQueue> encoded_;
        std::unique_ptr<wrtc::audio_factory::OpusLevel> level_;
        bytes::binary level_frame_;

        void send_pcm(uint8_t* sample, uint32_t sample_rate, uint8_t channel_count, const wrtc::models::FrameData& additional_data) const;

        static void fill_level(bytes::binary& frame, size_t channels, int16_t amplitude);

        void send_encoded(const uint8_t* packet, size_t size, uint8_t channel_count, const wrtc::models::FrameData& additional_data);

    public:
        AudioStreamer();

        ~AudioStreamer() override;

        webrtc::scoped_refptr<webrtc::MediaStreamTrackInterface> create_track() override;

        void send_data(uint8_t* sample, size_t size, wrtc::models::FrameData additional_data) override;

        [[nodiscard]] std::shared_ptr<wrtc::utils::encoded::EncodedQueue> encoded_queue() const;
    };
} // ntgcalls::media
