//
// Created by Lauren on 18/08/23.
//

#ifndef IS_ANDROID
#include <wrtc/video_factory/video_factory_config.hpp>
#include <wrtc/video_factory/ffmpeg/ffmpeg.hpp>
#include <wrtc/video_factory/software/google/google.hpp>
#include <wrtc/video_factory/software/openh264/openh264.hpp>
#include <wrtc/video_factory/software/vlc/vlc.hpp>

namespace wrtc::video_factory {

    VideoFactoryConfig::VideoFactoryConfig() {
        // FFmpeg (Hardware, AV1, VP9, VP8, H265, H264)
        ffmpeg::add_encoders(encoders);
        ffmpeg::add_decoders(decoders);

        add_software_encoders(encoders);
        add_software_decoders(decoders);
    }

    void VideoFactoryConfig::add_software_encoders(std::vector<VideoEncoderConfig>& encoders) {
        // Google (Software, VP9, VP8)
        google::add_encoders(encoders);

        // VLC (Software, AV1)
        vlc::add_encoders(encoders);

        // OpenH264 (Software, H264)
        openh264::add_encoders(encoders);
    }

    void VideoFactoryConfig::add_software_decoders(std::vector<VideoDecoderConfig>& decoders) {
        // Google (Software, VP9, VP8)
        google::add_decoders(decoders);

        // VLC (Software, AV1)
        vlc::add_decoders(decoders);

        // FFmpeg (Software, H265, H264)
        ffmpeg::add_software_decoders(decoders);
    }

    std::unique_ptr<VideoEncoderFactory> VideoFactoryConfig::create_video_encoder_factory() {
        return absl::make_unique<VideoEncoderFactory>(encoders);
    }

    std::unique_ptr<VideoDecoderFactory> VideoFactoryConfig::create_video_decoder_factory() {
        return absl::make_unique<VideoDecoderFactory>(decoders);
    }

} // wrtc::video_factory
#endif
