//
// Created by Lauren on 05/12/26.
//

#pragma once

#include <api/environment/environment.h>
#include <api/video_codecs/video_decoder.h>
#include <wrtc/video_factory/video_report.hpp>

namespace wrtc::video_factory {
    class ReportingVideoDecoder final: public webrtc::VideoDecoder {
        webrtc::Environment env_;
        std::unique_ptr<VideoDecoder> decoder_;
        VideoReport report_;

    public:
        ReportingVideoDecoder(const webrtc::Environment& env, std::unique_ptr<VideoDecoder> decoder, const std::string& codec);

        bool Configure(const Settings& settings) override;

        using VideoDecoder::Decode;

        int32_t Decode(const webrtc::EncodedImage& input_image, int64_t render_time_ms) override;

        int32_t RegisterDecodeCompleteCallback(webrtc::DecodedImageCallback* callback) override;

        int32_t Release() override;

        [[nodiscard]] DecoderInfo GetDecoderInfo() const override;

        [[nodiscard]] const char* ImplementationName() const override;
    };
} // wrtc::video_factory
