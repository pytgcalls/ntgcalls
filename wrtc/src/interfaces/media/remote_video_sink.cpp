//
// Created by Lauren on 26/10/24.
//

#include <wrtc/interfaces/media/remote_video_sink.hpp>

namespace wrtc::interfaces::media {
    RemoteVideoSink::RemoteVideoSink(const std::function<void(uint32_t, std::unique_ptr<webrtc::VideoFrame>)>& callback, const std::function<void(uint32_t, utils::encoded::EncodedFrame)>& encoded_callback, const std::function<void(uint32_t)>& removed_callback): frame_callback_(callback), encoded_callback_(encoded_callback), removed_callback_(removed_callback) {}

    RemoteVideoSink::~RemoteVideoSink() {
        frame_callback_ = nullptr;
        encoded_callback_ = nullptr;
        removed_callback_ = nullptr;
    }

    void RemoteVideoSink::send_frame(const uint32_t ssrc, std::unique_ptr<webrtc::VideoFrame> frame) const {
        frame_callback_(ssrc, std::move(frame));
    }

    void RemoteVideoSink::send_encoded_frame(const uint32_t ssrc, utils::encoded::EncodedFrame frame) const {
        encoded_callback_(ssrc, std::move(frame));
    }

    void RemoteVideoSink::remove_source(const uint32_t ssrc) const {
        removed_callback_(ssrc);
    }

    void RemoteVideoSink::set_encoded(const bool encoded) {
        encoded_ = encoded;
    }

    bool RemoteVideoSink::encoded() const {
        return encoded_;
    }

    void RemoteVideoSink::set_acceleration(const models::VideoAcceleration& acceleration) {
        const std::lock_guard lock(acceleration_mutex_);
        acceleration_ = acceleration;
    }

    models::VideoAcceleration RemoteVideoSink::acceleration() const {
        const std::lock_guard lock(acceleration_mutex_);
        return acceleration_;
    }
} // wrtc::interfaces::media
