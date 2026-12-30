//
// Created by Lauren on 27/11/26.
//

#include <filesystem>
#include <ntgcalls/exceptions.hpp>
#include <ntgcalls/media/video_sink.hpp>
#include <ntgcalls/media/containers/libav/libav_demuxer.hpp>
#include <ntgcalls/media/containers/libav/libav_format.hpp>
#include <ntgcalls/media/containers/libav/libav_probe.hpp>
#include <rtc_base/logging.h>
#include <wrtc/video_factory/passthrough/h264_profile.hpp>

extern "C" {
#include <libavformat/avformat.h>
}

namespace ntgcalls::media::containers {
    MediaInfo LibAvProbe::input(const std::string& path) {
        if (!std::filesystem::is_regular_file(path)) {
            RTC_LOG(LS_ERROR) << "Unable to open the file located at \"" << path << "\"";
            throw FileError("Unable to open the file located at \"" + path + "\"");
        }
        av_log_set_level(AV_LOG_QUIET);
        AVFormatContext* context = nullptr;
        if (avformat_open_input(&context, path.c_str(), nullptr, nullptr) < 0) {
            RTC_LOG(LS_ERROR) << "Unsupported or invalid container: " << path;
            throw FFmpegError("Unsupported or invalid container");
        }
        if (avformat_find_stream_info(context, nullptr) < 0) {
            avformat_close_input(&context);
            throw FFmpegError("Unable to read the container streams");
        }
        MediaInfo info;
        info.container = context->iformat->name;
        if (context->duration != AV_NOPTS_VALUE && context->duration > 0) {
            info.duration_ms = context->duration / (AV_TIME_BASE / 1000);
        }
        for (unsigned int i = 0; i < context->nb_streams; i++) {
            const auto* stream = context->streams[i];
            if (const auto type = stream->codecpar->codec_type; type == AVMEDIA_TYPE_AUDIO && !info.audio) {
                info.audio = audio_info(stream);
            } else if (type == AVMEDIA_TYPE_VIDEO && !info.video && !(stream->disposition & AV_DISPOSITION_ATTACHED_PIC)) {
                info.video = video_info(stream);
            }
        }
        avformat_close_input(&context);
        return info;
    }

    std::optional<wrtc::models::Codec> LibAvProbe::video_codec(const VideoDescription& description) {
        try {
            const auto info = input(description.input);
            return info.video ? forwarded_codec(*info.video, description) : std::nullopt;
        } catch (const std::exception&) {
            return std::nullopt;
        }
    }

    std::optional<wrtc::models::Codec> LibAvProbe::forwarded_codec(const VideoInfo& info, const VideoDescription& description) {
        const bool fits = (description.width <= 0 || info.width <= description.width) && (description.height <= 0 || info.height <= description.height);
        const bool within_rate = description.fps == 0 || info.frame_rate <= description.fps + VideoSink::kFrameRateTolerance;
        if (!info.passthrough || !fits || !within_rate) {
            return std::nullopt;
        }
        const auto* descriptor = avcodec_descriptor_get_by_name(info.codec.c_str());
        return descriptor ? LibAvDemuxer::video_codec(descriptor->id) : std::nullopt;
    }

    MediaInfo LibAvProbe::output(const std::string& path) {
        MediaInfo info;
        const auto format = LibAvFormat::from_path(path);
        if (!format || !av_guess_format(LibAvFormat::output_name(*format), nullptr, nullptr)) {
            return info;
        }
        info.container = LibAvFormat::output_name(*format);
        if (const auto encoder = LibAvFormat::pcm_encoder(*format); encoder != AV_CODEC_ID_NONE) {
            if (avcodec_find_encoder(encoder)) {
                info.audio = AudioInfo{.codec = avcodec_get_name(encoder), .sample_rate = 0, .channels = 0, .supported = true, .passthrough = false};
            }
        } else if (*format == BaseMediaDescription::Format::WAV) {
            info.audio = AudioInfo{.codec = avcodec_get_name(AV_CODEC_ID_PCM_S16LE), .sample_rate = 0, .channels = 0, .supported = true, .passthrough = false};
        } else {
            info.audio = AudioInfo{.codec = avcodec_get_name(AV_CODEC_ID_OPUS), .sample_rate = 0, .channels = 0, .supported = true, .passthrough = true};
        }
        if (LibAvFormat::holds(*format, MediaKind::Video)) {
            info.video = VideoInfo{.codec = "", .width = 0, .height = 0, .frame_rate = 0, .b_frames = false, .supported = true, .passthrough = true};
        }
        return info;
    }

    AudioInfo LibAvProbe::audio_info(const AVStream* stream) {
        const auto* parameters = stream->codecpar;
        return {
            .codec = avcodec_get_name(parameters->codec_id),
            .sample_rate = static_cast<uint32_t>(parameters->sample_rate),
            .channels = static_cast<uint8_t>(parameters->ch_layout.nb_channels),
            .supported = parameters->codec_id == AV_CODEC_ID_OPUS || avcodec_find_decoder(parameters->codec_id) != nullptr,
            .passthrough = parameters->codec_id == AV_CODEC_ID_OPUS,
        };
    }

    VideoInfo LibAvProbe::video_info(const AVStream* stream) {
        const auto* parameters = stream->codecpar;
        return {
            .codec = avcodec_get_name(parameters->codec_id),
            .width = static_cast<uint16_t>(parameters->width),
            .height = static_cast<uint16_t>(parameters->height),
            .frame_rate = stream->avg_frame_rate.den ? av_q2d(stream->avg_frame_rate) : 0,
            .b_frames = parameters->video_delay > 0,
            .supported = LibAvDemuxer::video_codec(parameters->codec_id).has_value(),
            .passthrough = LibAvDemuxer::video_codec(parameters->codec_id).has_value() && parameters->video_delay == 0 && forwardable(parameters),
        };
    }

    bool LibAvProbe::forwardable(const AVCodecParameters* parameters) {
        switch (parameters->codec_id) {
        case AV_CODEC_ID_H264:
            return wrtc::video_factory::H264Profile::forwardable(parameters->profile & 0xFF, parameters->field_order == AV_FIELD_PROGRESSIVE || parameters->field_order == AV_FIELD_UNKNOWN);
        case AV_CODEC_ID_HEVC:
            return parameters->profile == AV_PROFILE_HEVC_MAIN || parameters->profile == AV_PROFILE_HEVC_MAIN_STILL_PICTURE;
        case AV_CODEC_ID_VP9:
            return parameters->profile == AV_PROFILE_VP9_0 || parameters->profile == AV_PROFILE_UNKNOWN;
        default:
            return true;
        }
    }
} // ntgcalls::media::containers
