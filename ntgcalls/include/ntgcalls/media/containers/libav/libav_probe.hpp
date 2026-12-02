//
// Created by Lauren on 27/11/26.
//

#pragma once

#include <optional>
#include <ntgcalls/media/probe/media_info.hpp>
#include <wrtc/models/codec.hpp>

struct AVCodecParameters;
struct AVStream;

namespace ntgcalls::media::containers {

    class LibAvProbe {
        static AudioInfo audio_info(const AVStream* stream);

        static VideoInfo video_info(const AVStream* stream);

        static bool forwardable(const AVCodecParameters* parameters);

    public:
        static MediaInfo input(const std::string& path);

        static MediaInfo output(const std::string& path);

        static std::optional<wrtc::models::Codec> video_codec(const std::string& path);
    };

} // ntgcalls::media::containers
