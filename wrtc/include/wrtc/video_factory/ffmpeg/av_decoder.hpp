//
// Created by Lauren on 05/11/24.
//

#pragma once

#ifndef IS_ANDROID
#include <deque>
#include <optional>
#include <vector>
#include <api/video_codecs/bitstream_parser.h>
#include <api/video_codecs/video_decoder.h>
#include <common_video/include/video_frame_buffer_pool.h>
#include <wrtc/models/video_acceleration.hpp>
#include <wrtc/utils/binary.hpp>
#include <wrtc/video_factory/ffmpeg/av_codec_context_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/av_frame_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_adapter.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_downloader.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_frame_buffer.hpp>
#include <wrtc/video_factory/ffmpeg/tone_mapper.hpp>

namespace ffmpeg {

    class AvDecoder final: public webrtc::VideoDecoder {
        static constexpr size_t kMaxPendingImages = 300;
        static constexpr size_t kMaxQueuedTimestamps = 32;
        static constexpr size_t kMaxHardwareErrors = 5;
        static constexpr int kExtraHardwareFrames = 8;

        enum DecoderEvent {
            DecoderEventInit = 0,
            DecoderEventError = 1,
            DecoderEventMax = 16,
        };

        webrtc::VideoCodecType codec_type_;
        std::unique_ptr<AVCodecContext, AVCodecContextDeleter> av_context_;
        std::unique_ptr<webrtc::BitstreamParser> bitstream_parser_;
        std::unique_ptr<AVFrame, AVFrameDeleter> av_frame_;
        AVPixelFormat hardware_format_ = AV_PIX_FMT_NONE;
        webrtc::VideoFrameBufferPool ffmpeg_buffer_pool_;
        wrtc::models::HdrMapping hdr_;
        std::optional<HardwareAdapter> adapter_;
        std::shared_ptr<HardwareDownloader> downloader_;
        webrtc::DecodedImageCallback* decoded_image_callback_;
        bool has_reported_init_;
        bool has_reported_error_;
        bool hardware_only_;
        bool hardware_lost_ = false;
        bool software_only_;
        bool format_checked_ = false;
        std::deque<uint32_t> timestamps_;
        uint32_t output_timestamp_ = 0;
        bool fell_back_ = false;
        size_t hardware_errors_ = 0;
        std::vector<webrtc::EncodedImage> pending_;
        std::optional<Settings> settings_;

        void report_init();

        void report_error();

        static int av_get_buffer2(AVCodecContext* context, AVFrame* av_frame, int flags);

        static void av_free_buffer2(void* opaque, bytes::byte*);

        static AVPixelFormat av_get_format(AVCodecContext* context, const AVPixelFormat* formats);

        static std::vector<const AVCodec*> candidates(AVCodecID id, const std::optional<HardwareAdapter>& adapter);

        bool open(const Settings& settings, const AVCodec* codec);

        bool attach(const AVCodec* codec, const std::optional<HardwareAdapter>& adapter);

        void attach_hardware_device(const AVCodec* codec);

        void apply_color_space(const webrtc::EncodedImage& input_image) const;

        int32_t receive(const webrtc::EncodedImage& input_image);

        void queue_timestamp(uint32_t timestamp);

        uint32_t next_timestamp(uint32_t fallback);

        bool discard_colors() const;

        [[nodiscard]] AVPixelFormat software_format() const;

        int32_t decode(const webrtc::EncodedImage& input_image);

        int32_t fall_back_to_software(const std::string& reason);

        int32_t decoding_error(const char* call, int result);

        void prefetch(const webrtc::scoped_refptr<HardwareFrameBuffer>& buffer);

        int32_t deliver_hardware_frame(const webrtc::EncodedImage& input_image, std::optional<int> qp, bool discarded);

        void deliver(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer, const webrtc::EncodedImage& input_image, std::optional<int> qp, bool tone_mapped) const;

        bool is_initialized() const;

    public:
        AvDecoder(webrtc::VideoCodecType codec_type, const wrtc::models::VideoAcceleration& acceleration, bool hardware_only = false);

        static bool hardware_available(AVCodecID id);

        static std::optional<AVHWDeviceType> hardware_device(AVCodecID id);

        static bool supports(AVCodecID id, const HardwareAdapter& adapter);

        ~AvDecoder() override;

        bool Configure(const Settings& settings) override;

        int32_t RegisterDecodeCompleteCallback(webrtc::DecodedImageCallback* callback) override;

        int32_t Decode(const webrtc::EncodedImage& input_image, bool missing_frames, int64_t render_time_ms) override;

        int32_t Release() override;

        [[nodiscard]] DecoderInfo GetDecoderInfo() const override;
    };

} // ffmpeg
#endif
