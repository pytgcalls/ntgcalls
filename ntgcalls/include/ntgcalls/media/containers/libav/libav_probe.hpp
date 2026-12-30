//
// Created by Lauren on 27/11/26.
//

#pragma once

#include <optional>
#include <ntgcalls/media/media_description.hpp>
#include <ntgcalls/media/probe/media_info.hpp>
#include <wrtc/models/codec.hpp>

struct AVCodecParameters;
struct AVStream;

namespace ntgcalls::media::containers {

    class LibAvProbe {
        static AudioInfo audio_info(const AVStream* stream);

        static bool forwardable(const AVCodecParameters* parameters);

    public:
        static MediaInfo input(const std::string& path);

        static MediaInfo output(const std::string& path);

        static std::optional<wrtc::models::Codec> video_codec(const VideoDescription& description);

        static std::optional<wrtc::models::Codec> forwarded_codec(const VideoInfo& info, const VideoDescription& description);

        static VideoInfo video_info(const AVStream* stream);
    };

} // ntgcalls::media::containers
