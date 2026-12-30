//
// Created by Lauren on 20/11/26.
//

#pragma once

#include <array>
#include <deque>
#include <api/environment/environment.h>
#include <api/video_codecs/sdp_video_format.h>
#include <api/video_codecs/video_decoder.h>
#include <api/video_codecs/video_decoder_factory.h>
#include <api/video_codecs/video_encoder.h>
#include <modules/video_coding/svc/scalable_video_controller.h>
#include <wrtc/models/resolution_limit.hpp>
#include <wrtc/utils/encoded/encoded_queue.hpp>
#include <wrtc/video_factory/passthrough/threaded_decoder.hpp>

namespace ffmpeg {
    class HardwareFrameBuffer;
} // ffmpeg

namespace wrtc::video_factory {
    class PassthroughVideoEncoder final: public webrtc::VideoEncoder {
        static constexpr size_t kMaxPendingFrames = 900;
        static constexpr size_t kMaxBacklogFrames = ThreadedDecoder::kMaxQueuedFrames;
        static constexpr size_t kPreparedFrames = 2;
        static constexpr double kMinBitsPerPixel = 0.04;
        static constexpr int kMinAdaptiveFps = 10;
        static constexpr double kLowBitrateRatio = 0.8;
        static constexpr double kRecoveredBitrateRatio = 1.1;
        static constexpr int64_t kBitrateWindowUs = 2000000;
        static constexpr int64_t kBitrateHoldUs = 5000000;
        static constexpr std::array kScaleEighths = {8, 6, 4, 3, 2};
        static constexpr int kMinScaledSide = 320;
        static constexpr int kSmoothFps = 20;
        static constexpr double kUpscaleMargin = 1.3;
        static constexpr int64_t kDownscaleHoldUs = 2000000;
        static constexpr double kIntervalSmoothing = 0.1;
        static constexpr double kEncodeSmoothing = 0.1;
        static constexpr double kEncodeHeadroom = 0.8;
        static constexpr double kDecimationTolerance = 0.1;
        static constexpr double kDecimationSlack = 0.02;
        static constexpr double kRoundingBand = 0.1;
        static constexpr double kKeepPhase = 0.5;
        static constexpr int64_t kFpsRaiseHoldUs = 2000000;

        enum class Mode {
            Forward,
            Encode
        };

        webrtc::Environment env_;
        std::shared_ptr<utils::encoded::EncodedQueue> queue_;
        std::unique_ptr<VideoEncoder> encoder_;
        webrtc::VideoDecoderFactory* decoder_factory_;
        ThreadedDecoder decoder_;
        std::optional<models::Codec> decoder_codec_;
        webrtc::SdpVideoFormat format_;
        models::Codec codec_;
        webrtc::VideoCodec codec_settings_{};
        std::optional<Settings> settings_;
        std::optional<RateControlParameters> rates_;
        webrtc::EncodedImageCallback* callback_ = nullptr;
        bool encoder_initialized_ = false;
        Mode mode_ = Mode::Forward;
        std::vector<utils::encoded::EncodedFrame> pending_;
        std::optional<webrtc::VideoFrame> decoded_;
        std::deque<DecodedOutput> prepared_;
        uint32_t decode_timestamp_ = 0;
        std::optional<uint32_t> last_rtp_timestamp_;
        std::optional<uint32_t> top_temporal_layer_;
        std::optional<uint32_t> newest_target_;
        int64_t last_source_us_ = -1;
        double source_interval_us_ = 0;
        double encode_us_ = 0;
        size_t decimation_ = 1;
        int64_t decimation_change_us_ = -1;
        std::optional<int64_t> last_kept_us_;
        bool late_keyframe_ = false;
        int64_t window_start_us_ = -1;
        size_t window_bytes_ = 0;
        double source_bps_ = 0;
        int64_t bitrate_change_us_ = -1;
        bool bitrate_low_ = false;
        bool reordered_ = false;
        bool rate_limited_ = false;
        std::string profile_issue_;
        bool forwarded_ = false;
        bool skipped_ = false;
        bool pipelined_ = true;
        bool adaptive_fps_;
        models::ResolutionLimit max_resolution_;
        size_t scale_ = 0;
        size_t pending_scale_ = 0;
        int64_t scale_change_us_ = -1;
        std::unique_ptr<webrtc::ScalableVideoController> svc_controller_;

        [[nodiscard]] bool compatible(const utils::encoded::EncodedFrame& frame) const;

        void detect_reordering(const utils::encoded::EncodedFrame& frame);

        void reset_output();

        void release_fallback();

        static int layer_alignment(const webrtc::VideoCodec& codec);

        [[nodiscard]] bool adapts_resolution() const;

        [[nodiscard]] webrtc::VideoCodec scaled_codec(size_t scale) const;

        [[nodiscard]] int affordable_fps(double bps, const webrtc::VideoCodec& codec) const;

        [[nodiscard]] size_t affordable_scale(double bps) const;

        void update_scale(double bps, int64_t timestamp_us);

        void apply_scale(size_t scale);

        static size_t ceil_ratio(double ratio, bool raising);

        static size_t round_ratio(double ratio, bool raising);

        [[nodiscard]] size_t needed_decimation(double source_fps, bool raising) const;

        void track_source_interval(int64_t timestamp_us);

        void update_decimation(double source_fps, int64_t timestamp_us);

        bool due(int64_t timestamp_us);

        void detect_profile(const utils::encoded::EncodedFrame& frame);

        [[nodiscard]] bool mismatched(const utils::encoded::EncodedFrame& frame) const;

        [[nodiscard]] std::string incompatibility(const utils::encoded::EncodedFrame& frame, bool key_requested) const;

        static std::string h264_profile_issue(const bytes::binary& payload);

        static std::string h265_profile_issue(const bytes::binary& payload);

        static std::string vp9_profile_issue(const bytes::binary& payload);

        static bool has_b_slices(const bytes::binary& payload);

        static bool h264_referenced(const bytes::binary& payload);

        bool h265_referenced(const bytes::binary& payload);

        bool referenced(const utils::encoded::EncodedFrame& frame);

        void forward(const utils::encoded::EncodedFrame& frame, const webrtc::VideoFrame& input, uint32_t rtp_timestamp);

        static const ffmpeg::HardwareFrameBuffer* hardware_buffer(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer);

        [[nodiscard]] bool downloads(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer) const;

        [[nodiscard]] size_t prepared_depth(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer) const;

        void prepare(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer) const;

        void encode_ready(const webrtc::VideoFrame& frame, bool key_requested);

        void encode(const webrtc::VideoFrame& input, uint32_t rtp_timestamp, int64_t timestamp_us, bool keyframe);

        void encode_prepared(const webrtc::VideoFrame& input, const DecodedOutput& output);

        bool ensure_decoder(models::Codec codec);

        bool ensure_encoder();

        void decode(const utils::encoded::EncodedFrame& frame, std::optional<DecodeTarget> target);

        void track_bitrate(size_t bytes, int64_t timestamp_us);

        void skip_backlog(std::vector<utils::encoded::EncodedFrame>& frames, int64_t timestamp_us);

        static size_t last_shown(const std::vector<utils::encoded::EncodedFrame>& frames);

        void warn_skipped();

        static int64_t capture_offset_ms(const utils::encoded::EncodedFrame& encoded, const webrtc::VideoFrame& input);

        static uint32_t source_rtp_timestamp(const utils::encoded::EncodedFrame& encoded, const webrtc::VideoFrame& input);

        static int64_t source_timestamp_us(const utils::encoded::EncodedFrame& encoded, const webrtc::VideoFrame& input);

        uint32_t monotonic(uint32_t timestamp);

        void update_bitrate_state(double available_bps, int64_t timestamp_us);

        [[nodiscard]] size_t top_layer() const;

        static models::Codec codec_from_name(const std::string& name);

        static webrtc::VideoCodecType codec_type(models::Codec codec);

    public:
        static std::string codec_name(models::Codec codec);

        PassthroughVideoEncoder(webrtc::Environment env, std::shared_ptr<utils::encoded::EncodedQueue> queue, std::unique_ptr<VideoEncoder> encoder, webrtc::VideoDecoderFactory* decoder_factory, webrtc::SdpVideoFormat format);

        ~PassthroughVideoEncoder() override;

        int InitEncode(const webrtc::VideoCodec* codec_settings, const Settings& settings) override;

        int32_t RegisterEncodeCompleteCallback(webrtc::EncodedImageCallback* callback) override;

        int32_t Release() override;

        int32_t Encode(const webrtc::VideoFrame& frame, const std::vector<webrtc::VideoFrameType>* frame_types) override;

        void SetRates(const RateControlParameters& parameters) override;

        void OnPacketLossRateUpdate(float packet_loss_rate) override;

        void OnRttUpdate(int64_t rtt_ms) override;

        void OnLossNotification(const LossNotification& loss_notification) override;

        [[nodiscard]] EncoderInfo GetEncoderInfo() const override;
    };
} // wrtc::video_factory
