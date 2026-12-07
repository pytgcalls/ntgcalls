//
// Created by Lauren on 18/08/23.
//

#include <algorithm>
#include <api/video_codecs/video_encoder_software_fallback_wrapper.h>
#include <wrtc/models/video_acceleration.hpp>
#include <wrtc/video_factory/video_encoder_factory.hpp>

namespace wrtc::video_factory {
    std::unique_ptr<webrtc::VideoEncoder> VideoEncoderFactory::Create(const webrtc::Environment& env, const webrtc::SdpVideoFormat& format) {
        const std::lock_guard lock(mutex_);
        std::unique_ptr<webrtc::VideoEncoder> hardware_encoder;
        const bool software = models::VideoAcceleration::from(format.parameters).software_encoding();
        int n = 0;
        for (const auto& enc : encoders_) {
            bool supported = false;
            for (const auto& f : formats_[n++]) {
                supported = supported || f.IsSameCodec(format);
            }
            if (!supported) {
                continue;
            }
            auto encoder = enc.create_video_codec(env, format);
            if (!encoder || (software && encoder->GetEncoderInfo().is_hardware_accelerated)) {
                continue;
            }
            if (hardware_encoder) {
                return webrtc::CreateVideoEncoderSoftwareFallbackWrapper(env, std::move(encoder), std::move(hardware_encoder), false);
            }
            if (!encoder->GetEncoderInfo().is_hardware_accelerated) {
                return encoder;
            }
            hardware_encoder = std::move(encoder);
        }
        return hardware_encoder;
    }

    std::vector<webrtc::SdpVideoFormat> VideoEncoderFactory::GetSupportedFormats() const {
        const std::lock_guard lock(mutex_);
        formats_.clear();
        std::vector<webrtc::SdpVideoFormat> r;
        for (const auto& enc : encoders_) {
            const auto formats = enc.get_supported_formats();
            for (const auto& format : formats) {
                if (std::ranges::find(r, format) == r.end()) {
                    r.push_back(format);
                }
            }
            formats_.push_back(formats);
        }
        return r;
    }
} // wrtc::video_factory
