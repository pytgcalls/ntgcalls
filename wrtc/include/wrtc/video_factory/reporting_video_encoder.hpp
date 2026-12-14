//
// Created by Lauren on 05/12/26.
//

#pragma once

#include <atomic>
#include <api/environment/environment.h>
#include <api/video_codecs/video_encoder.h>
#include <wrtc/video_factory/video_report.hpp>

namespace wrtc::video_factory {
    class ReportingVideoEncoder final: public webrtc::VideoEncoder, public webrtc::EncodedImageCallback {
        webrtc::Environment env_;
        std::unique_ptr<VideoEncoder> encoder_;
        VideoReport report_;
        webrtc::EncodedImageCallback* callback_ = nullptr;
        std::atomic<uint32_t> allowed_bps_ = 0;

    public:
        ReportingVideoEncoder(const webrtc::Environment& env, std::unique_ptr<VideoEncoder> encoder, const std::string& codec);

        void SetFecControllerOverride(webrtc::FecControllerOverride* fec_controller_override) override;

        int InitEncode(const webrtc::VideoCodec* codec_settings, const Settings& settings) override;

        int32_t RegisterEncodeCompleteCallback(webrtc::EncodedImageCallback* callback) override;

        int32_t Release() override;

        int32_t Encode(const webrtc::VideoFrame& frame, const std::vector<webrtc::VideoFrameType>* frame_types) override;

        void SetRates(const RateControlParameters& parameters) override;

        void OnPacketLossRateUpdate(float packet_loss_rate) override;

        void OnRttUpdate(int64_t rtt_ms) override;

        void OnLossNotification(const LossNotification& loss_notification) override;

        [[nodiscard]] EncoderInfo GetEncoderInfo() const override;

        Result OnEncodedImage(const webrtc::EncodedImage& encoded_image, const webrtc::CodecSpecificInfo* codec_specific_info) override;

        void OnFrameDropped(uint32_t rtp_timestamp, int spatial_id, bool is_end_of_temporal_unit) override;
    };
} // wrtc::video_factory
