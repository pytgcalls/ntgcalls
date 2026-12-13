//
// Created by Lauren on 12/08/23.
//

#pragma once

#include <ntgcalls/media/base_streamer.hpp>
#include <ntgcalls/media/video_sink.hpp>
#include <wrtc/interfaces/media/rtc_video_source.hpp>
#include <wrtc/utils/encoded/encoded_queue.hpp>

namespace ntgcalls::media {
    class VideoStreamer final: public VideoSink, public BaseStreamer {
        std::unique_ptr<wrtc::interfaces::media::RTCVideoSource> video_;
        std::shared_ptr<wrtc::utils::encoded::EncodedQueue> encoded_;
        int64_t next_shown_us_ = -1;

        bool keeps_frame(uint8_t fps);

        [[nodiscard]] bool exceeds_frame_rate(uint8_t fps) const;

        bool within_frame_rate(uint8_t fps);

        static wrtc::models::FrameData fit(wrtc::models::FrameData frame, int16_t width, int16_t height);

    public:
        VideoStreamer();

        ~VideoStreamer() override;

        webrtc::scoped_refptr<webrtc::MediaStreamTrackInterface> create_track() override;

        void send_data(uint8_t* sample, size_t size, wrtc::models::FrameData additional_data) override;

        [[nodiscard]] std::shared_ptr<wrtc::utils::encoded::EncodedQueue> encoded_queue() const;
    };
} // ntgcalls::media
