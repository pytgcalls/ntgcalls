//
// Created by Lauren on 05/12/26.
//

#include <wrtc/video_factory/reporting_video_decoder.hpp>

namespace wrtc::video_factory {
    ReportingVideoDecoder::ReportingVideoDecoder(const webrtc::Environment& env, std::unique_ptr<VideoDecoder> decoder, const std::string& codec): env_(env), decoder_(std::move(decoder)), report_("Receiving", "decoder", codec) {}

    bool ReportingVideoDecoder::Configure(const Settings& settings) {
        return decoder_->Configure(settings);
    }

    int32_t ReportingVideoDecoder::Decode(const webrtc::EncodedImage& input_image, const int64_t render_time_ms) {
        const int32_t result = decoder_->Decode(input_image, render_time_ms);
        report_.add(input_image, env_.clock().TimeInMicroseconds(), decoder_->GetDecoderInfo().implementation_name, std::nullopt);
        return result;
    }

    int32_t ReportingVideoDecoder::RegisterDecodeCompleteCallback(webrtc::DecodedImageCallback* callback) {
        return decoder_->RegisterDecodeCompleteCallback(callback);
    }

    int32_t ReportingVideoDecoder::Release() {
        return decoder_->Release();
    }

    webrtc::VideoDecoder::DecoderInfo ReportingVideoDecoder::GetDecoderInfo() const {
        return decoder_->GetDecoderInfo();
    }

    const char* ReportingVideoDecoder::ImplementationName() const {
        return decoder_->ImplementationName();
    }
} // wrtc::video_factory
