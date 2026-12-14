//
// Created by Lauren on 01/12/26.
//

#pragma once

#ifndef IS_ANDROID
#include <map>
#include <optional>
#include <span>
#include <api/video/encoded_image.h>
#include <api/video/video_frame.h>
#include <api/video_codecs/bitstream_parser.h>
#include <api/video_codecs/video_encoder.h>
#include <modules/video_coding/svc/scalable_video_controller.h>
#include <wrtc/video_factory/ffmpeg/av_buffer_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/av_codec_context_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/av_frame_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/av_packet_deleter.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_adapter.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_scaler.hpp>

namespace ffmpeg {

    class HardwareEncoder final: public webrtc::VideoEncoder {
        static constexpr int kLowQpThreshold = 24;
        static constexpr int kHighQpThreshold = 37;
        static constexpr int kKeyFrameInterval = 3000;
        static constexpr int kHardwarePoolSize = 8;
        static constexpr int kProbeWidth = 1280;
        static constexpr int kProbeHeight = 720;
        static constexpr int kProbeFramerate = 30;
        static constexpr int64_t kProbeBitrate = 1000000;
        static constexpr uint8_t kH265FillerType = 38;
        static constexpr int kResolutionAlignment = 8;
        static constexpr double kReopenBitrateRatio = 1.25;
        static constexpr int64_t kFramerateWindowUs = 2000000;
        static constexpr int64_t kReopenCooldownUs = 2000000;
        static constexpr int64_t kDrainingRampCooldownUs = 5000000;
        static constexpr int64_t kDrainingSettledUs = 10000000;
        static constexpr double kDrainingRampRatio = 1.75;
        static constexpr double kDrainingFramerateRatio = 2.0;
        static constexpr double kSevereDropRatio = 2.0;
        static constexpr int64_t kDrainingMinBitrate = 150000;
        static constexpr int64_t kFramerateGapUs = 250000;
        static constexpr int kPipelinedAsyncDepth = 2;
        static constexpr double kBusyEncodeRatio = 0.8;

        const AVCodec* codec_;
        webrtc::VideoCodecType codec_type_;
        std::optional<HardwareAdapter> adapter_;
        std::unique_ptr<webrtc::BitstreamParser> bitstream_parser_;
        std::unique_ptr<AVCodecContext, AVCodecContextDeleter> context_;
        std::unique_ptr<AVBufferRef, AVBufferDeleter> device_;
        std::unique_ptr<AVFrame, AVFrameDeleter> frame_;
        std::unique_ptr<AVPacket, AVPacketDeleter> packet_;
        std::map<int64_t, webrtc::VideoFrame> pending_frames_;
        std::unique_ptr<webrtc::ScalableVideoController> svc_controller_;
        std::map<int64_t, webrtc::ScalableVideoController::LayerFrameConfig> layer_configs_;
        webrtc::EncodedImageCallback* callback_ = nullptr;
        webrtc::EncodedImage encoded_image_;
        int framerate_ = 0;
        int opened_framerate_ = 0;
        int measured_framerate_ = 0;
        int window_frames_ = 0;
        int64_t window_start_us_ = -1;
        int64_t last_frame_us_ = -1;
        int64_t window_encode_us_ = 0;
        int async_depth_ = 1;
        int opened_async_depth_ = 1;
        int64_t bitrate_ = 0;
        int64_t opened_bitrate_ = 0;
        int64_t last_reopen_us_ = -1;
        int64_t next_pts_ = 0;
        HardwareScaler scaler_;
        bool gpu_input_ = true;

        int32_t open(int width, int height);

        [[nodiscard]] bool needs_reopen(int width, int height) const;

        static bool outside_ratio(double value, double reference, double ratio);

        void measure_framerate(int64_t encode_us);

        [[nodiscard]] int effective_framerate() const;

        static bool follows_bitrate(const AVCodec* codec);

        static bool drains_on_reopen(const AVCodec* codec);

        [[nodiscard]] bool fill_frame(const webrtc::VideoFrame& frame) const;

        static int aligned(int size);

        std::unique_ptr<AVFrame, AVFrameDeleter> gpu_frame(const webrtc::VideoFrame& frame);

        [[nodiscard]] std::unique_ptr<AVFrame, AVFrameDeleter> cpu_frame(const webrtc::VideoFrame& frame) const;

        int submit(AVFrame* input, int64_t pts, bool key_frame) const;

        int32_t send_frame(const webrtc::VideoFrame& frame, bool key_frame);

        int32_t receive_packets();

        [[nodiscard]] int32_t fall_back_to_software() const;

        [[nodiscard]] bool is_filler(uint8_t header) const;

        [[nodiscard]] webrtc::scoped_refptr<webrtc::EncodedImageBuffer> without_filler(std::span<const uint8_t> data) const;

        static bool open_context(AVCodecContext* context, const AVCodec* codec, int width, int height, int framerate, int64_t bitrate, int async_depth, std::unique_ptr<AVBufferRef, AVBufferDeleter>& device, bool hardware_frames, const std::optional<HardwareAdapter>& adapter, bool high_profile);

        static std::unique_ptr<AVCodecContext, AVCodecContextDeleter> create_context(const AVCodec* codec, int width, int height, int framerate, int64_t bitrate, int async_depth, std::unique_ptr<AVBufferRef, AVBufferDeleter>& device, const std::optional<HardwareAdapter>& adapter);

        static bool prefers_hardware_frames(const AVCodec* codec);

        static bool attach_hardware_frames(AVCodecContext* context, const AVCodec* codec, std::unique_ptr<AVBufferRef, AVBufferDeleter>& device, const std::optional<HardwareAdapter>& adapter);

        static AVPixelFormat software_format(const AVCodec* codec);

        static void set_low_latency_options(const AVCodecContext* context, int async_depth);

        static void set_profile(AVCodecContext* context, bool high_profile);

        static bool probe(const AVCodec* codec, const std::optional<HardwareAdapter>& adapter);

    public:
        HardwareEncoder(const AVCodec* codec, webrtc::VideoCodecType codec_type, const std::optional<HardwareAdapter>& adapter);

        ~HardwareEncoder() override;

        static const AVCodec* find(AVCodecID codec_id, const std::optional<HardwareAdapter>& adapter = std::nullopt);

        int32_t InitEncode(const webrtc::VideoCodec* codec_settings, const Settings& settings) override;

        int32_t RegisterEncodeCompleteCallback(webrtc::EncodedImageCallback* callback) override;

        int32_t Release() override;

        int32_t Encode(const webrtc::VideoFrame& frame, const std::vector<webrtc::VideoFrameType>* frame_types) override;

        void SetRates(const RateControlParameters& parameters) override;

        [[nodiscard]] EncoderInfo GetEncoderInfo() const override;
    };

} // ffmpeg
#endif
