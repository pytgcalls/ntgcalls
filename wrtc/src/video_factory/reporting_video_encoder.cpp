//
// Created by Lauren on 05/12/26.
//

#include <wrtc/video_factory/reporting_video_encoder.hpp>

namespace wrtc::video_factory {
    ReportingVideoEncoder::ReportingVideoEncoder(const webrtc::Environment& env, std::unique_ptr<VideoEncoder> encoder, const std::string& codec): env_(env), encoder_(std::move(encoder)), report_("Sending", "encoder", codec) {}

    void ReportingVideoEncoder::SetFecControllerOverride(webrtc::FecControllerOverride* fec_controller_override) {
        encoder_->SetFecControllerOverride(fec_controller_override);
    }

    int ReportingVideoEncoder::InitEncode(const webrtc::VideoCodec* codec_settings, const Settings& settings) {
        return encoder_->InitEncode(codec_settings, settings);
    }

    int32_t ReportingVideoEncoder::RegisterEncodeCompleteCallback(webrtc::EncodedImageCallback* callback) {
        callback_ = callback;
        return encoder_->RegisterEncodeCompleteCallback(callback ? this : nullptr);
    }

    int32_t ReportingVideoEncoder::Release() {
        return encoder_->Release();
    }

    int32_t ReportingVideoEncoder::Encode(const webrtc::VideoFrame& frame, const std::vector<webrtc::VideoFrameType>* frame_types) {
        return encoder_->Encode(frame, frame_types);
    }

    void ReportingVideoEncoder::SetRates(const RateControlParameters& parameters) {
        allowed_bps_ = parameters.bitrate.get_sum_bps();
        encoder_->SetRates(parameters);
    }

    void ReportingVideoEncoder::OnPacketLossRateUpdate(const float packet_loss_rate) {
        encoder_->OnPacketLossRateUpdate(packet_loss_rate);
    }

    void ReportingVideoEncoder::OnRttUpdate(const int64_t rtt_ms) {
        encoder_->OnRttUpdate(rtt_ms);
    }

    void ReportingVideoEncoder::OnLossNotification(const LossNotification& loss_notification) {
        encoder_->OnLossNotification(loss_notification);
    }

    webrtc::VideoEncoder::EncoderInfo ReportingVideoEncoder::GetEncoderInfo() const {
        return encoder_->GetEncoderInfo();
    }

    webrtc::EncodedImageCallback::Result ReportingVideoEncoder::OnEncodedImage(const webrtc::EncodedImage& encoded_image, const webrtc::CodecSpecificInfo* codec_specific_info) {
        report_.add(encoded_image, env_.clock().TimeInMicroseconds(), encoder_->GetEncoderInfo().implementation_name, allowed_bps_.load());
        return callback_->OnEncodedImage(encoded_image, codec_specific_info);
    }

    void ReportingVideoEncoder::OnFrameDropped(const uint32_t rtp_timestamp, const int spatial_id, const bool is_end_of_temporal_unit) {
        callback_->OnFrameDropped(rtp_timestamp, spatial_id, is_end_of_temporal_unit);
    }
} // wrtc::video_factory
