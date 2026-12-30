//
// Created by Lauren on 20/11/26.
//

#include <algorithm>
#include <cmath>
#include <utility>
#include <api/units/time_delta.h>
#include <api/video/encoded_image.h>
#include <common_video/h264/h264_common.h>
#include <common_video/h264/sps_parser.h>
#include <common_video/h265/h265_common.h>
#include <common_video/h265/h265_sps_parser.h>
#include <media/base/media_constants.h>
#include <modules/video_coding/codecs/interface/common_constants.h>
#include <modules/video_coding/include/video_codec_interface.h>
#include <wrtc/models/video_acceleration.hpp>
#include <modules/video_coding/include/video_error_codes.h>
#include <modules/video_coding/svc/create_scalability_structure.h>
#include <modules/video_coding/utility/simulcast_utility.h>
#include <modules/video_coding/utility/vp9_uncompressed_header_parser.h>
#include <rtc_base/bitstream_reader.h>
#include <rtc_base/cpu_info.h>
#include <rtc_base/logging.h>
#include <rtc_base/time_utils.h>
#include <wrtc/video_factory/codec_specific.hpp>
#include <wrtc/video_factory/ffmpeg/hardware_frame_buffer.hpp>
#include <wrtc/video_factory/passthrough/h264_profile.hpp>
#include <wrtc/video_factory/passthrough/passthrough_video_encoder.hpp>

namespace wrtc::video_factory {
    PassthroughVideoEncoder::PassthroughVideoEncoder(webrtc::Environment env, std::shared_ptr<utils::encoded::EncodedQueue> queue, std::unique_ptr<VideoEncoder> encoder, webrtc::VideoDecoderFactory* decoder_factory, webrtc::SdpVideoFormat format):
    env_(std::move(env)), queue_(std::move(queue)), encoder_(std::move(encoder)), decoder_factory_(decoder_factory), format_(std::move(format)), codec_(codec_from_name(format_.name)), adaptive_fps_(models::VideoAcceleration::from(format_.parameters).adaptive_fps), max_resolution_(models::ResolutionLimit::from(format_.parameters)) {}

    PassthroughVideoEncoder::~PassthroughVideoEncoder() {
        PassthroughVideoEncoder::Release();
    }

    int PassthroughVideoEncoder::InitEncode(const webrtc::VideoCodec* codec_settings, const Settings& settings) {
        codec_settings_ = *codec_settings;
        settings_ = settings;
        scale_ = 0;
        pending_scale_ = 0;
        scale_change_us_ = -1;
        svc_controller_ = codec_ == models::Codec::AV1 ? webrtc::CreateScalabilityStructure(webrtc::ScalabilityMode::kL1T1) : nullptr;
        if (const auto scaled = scaled_codec(scale_); encoder_initialized_ && encoder_->InitEncode(&scaled, settings) != WEBRTC_VIDEO_CODEC_OK) {
            encoder_initialized_ = false;
        }
        return WEBRTC_VIDEO_CODEC_OK;
    }

    int32_t PassthroughVideoEncoder::RegisterEncodeCompleteCallback(webrtc::EncodedImageCallback* callback) {
        callback_ = callback;
        if (encoder_initialized_) {
            encoder_->RegisterEncodeCompleteCallback(callback);
        }
        return WEBRTC_VIDEO_CODEC_OK;
    }

    void PassthroughVideoEncoder::release_fallback() {
        if (encoder_initialized_) {
            encoder_->Release();
            encoder_initialized_ = false;
        }
        decoder_.reset(nullptr);
        decoder_codec_ = std::nullopt;
        pipelined_ = true;
        decoded_ = std::nullopt;
        reset_output();
    }

    int32_t PassthroughVideoEncoder::Release() {
        release_fallback();
        pending_.clear();
        mode_ = Mode::Forward;
        return WEBRTC_VIDEO_CODEC_OK;
    }

    int32_t PassthroughVideoEncoder::Encode(const webrtc::VideoFrame& frame, const std::vector<webrtc::VideoFrameType>* frame_types) {
        if (!callback_) {
            return WEBRTC_VIDEO_CODEC_UNINITIALIZED;
        }
        bool key_requested = false;
        if (frame_types) {
            for (const auto type : *frame_types) {
                key_requested |= type == webrtc::VideoFrameType::kVideoFrameKey;
            }
        }
        std::vector<utils::encoded::EncodedFrame> frames;
        while (auto encoded = queue_->pop()) {
            frames.push_back(std::move(*encoded));
        }
        skip_backlog(frames, frame.timestamp_us());
        const size_t latest = last_shown(frames);
        for (size_t i = 0; i < frames.size(); i++) {
            auto& encoded = frames[i];
            detect_reordering(encoded);
            detect_profile(encoded);
            rate_limited_ |= encoded.rate_limited || !encoded.shown;
            const auto rtp_timestamp = source_rtp_timestamp(encoded, frame);
            const auto timestamp_us = source_timestamp_us(encoded, frame);
            const bool keyframe = encoded.frame_data.keyframe;
            track_bitrate(encoded.payload.size(), frame.timestamp_us());
            if (encoded.shown) {
                track_source_interval(timestamp_us);
            }
            if (keyframe) {
                pending_.clear();
            }
            if (mode_ == Mode::Forward && keyframe && encoder_initialized_ && compatible(encoded)) {
                release_fallback();
            }
            if (mode_ == Mode::Encode && keyframe && compatible(encoded)) {
                mode_ = Mode::Forward;
                decoder_.clear();
                reset_output();
                RTC_LOG(LS_INFO) << "Source keyframe reached, forwarding the encoded video again";
            }
            if (mode_ == Mode::Forward) {
                if (compatible(encoded) && (!key_requested || keyframe)) {
                    if (!forwarded_) {
                        RTC_LOG(LS_INFO) << "Forwarding the encoded " << codec_name(codec_) << " video without re-encoding it";
                        forwarded_ = true;
                    }
                    forward(encoded, frame, monotonic(rtp_timestamp));
                    key_requested = false;
                    if (pending_.size() < kMaxPendingFrames) {
                        pending_.push_back(std::move(encoded));
                    }
                    continue;
                }
                pending_.push_back(std::move(encoded));
                if (!ensure_decoder(pending_.back().frame_data.codec) || !ensure_encoder()) {
                    continue;
                }
                if (mismatched(pending_.back())) {
                    RTC_LOG(LS_INFO) << "Re-encoding the video, " << incompatibility(pending_.back(), key_requested);
                } else {
                    RTC_LOG(LS_INFO) << "Encoding the video until the next usable source keyframe, " << incompatibility(pending_.back(), key_requested);
                }
                const bool shown = pending_.back().shown;
                for (size_t j = 0; j < pending_.size(); j++) {
                    decode(pending_[j], shown && j + 1 == pending_.size() ? std::optional<DecodeTarget>({rtp_timestamp, timestamp_us, true}) : std::nullopt);
                }
                pending_.clear();
                mode_ = Mode::Encode;
                key_requested = !shown;
                continue;
            }
            if (!ensure_decoder(encoded.frame_data.codec) || (i != latest && !reordered_ && !referenced(encoded))) {
                continue;
            }
            decode(encoded, i == latest ? std::optional<DecodeTarget>({rtp_timestamp, timestamp_us, key_requested}) : std::nullopt);
            if (i == latest) {
                key_requested = false;
            }
            if (!pipelined_) {
                encode_ready(frame, key_requested);
            }
        }
        encode_ready(frame, key_requested);
        return WEBRTC_VIDEO_CODEC_OK;
    }

    void PassthroughVideoEncoder::skip_backlog(std::vector<utils::encoded::EncodedFrame>& frames, const int64_t timestamp_us) {
        if (mode_ != Mode::Encode || frames.size() <= kMaxBacklogFrames) {
            return;
        }
        size_t keyframe = 0;
        for (size_t i = frames.size() - 1; i > 0; i--) {
            if (frames[i].frame_data.keyframe) {
                keyframe = i;
                break;
            }
        }
        if (keyframe == 0) {
            return;
        }
        for (size_t i = 0; i < keyframe; i++) {
            track_bitrate(frames[i].payload.size(), timestamp_us);
        }
        frames.erase(frames.begin(), frames.begin() + static_cast<std::ptrdiff_t>(keyframe));
        warn_skipped();
    }

    size_t PassthroughVideoEncoder::last_shown(const std::vector<utils::encoded::EncodedFrame>& frames) {
        for (size_t i = frames.size(); i > 0; i--) {
            if (frames[i - 1].shown) {
                return i - 1;
            }
        }
        return frames.size();
    }

    void PassthroughVideoEncoder::warn_skipped() {
        if (!skipped_) {
            RTC_LOG(LS_WARNING) << "Encoding is slower than the source, skipping to the latest keyframe to keep up";
            skipped_ = true;
        }
    }

    int64_t PassthroughVideoEncoder::capture_offset_ms(const utils::encoded::EncodedFrame& encoded, const webrtc::VideoFrame& input) {
        return encoded.frame_data.absolute_capture_timestamp_ms - input.render_time_ms();
    }

    uint32_t PassthroughVideoEncoder::source_rtp_timestamp(const utils::encoded::EncodedFrame& encoded, const webrtc::VideoFrame& input) {
        return input.rtp_timestamp() + static_cast<uint32_t>(capture_offset_ms(encoded, input) * 90);
    }

    int64_t PassthroughVideoEncoder::source_timestamp_us(const utils::encoded::EncodedFrame& encoded, const webrtc::VideoFrame& input) {
        return input.timestamp_us() + capture_offset_ms(encoded, input) * 1000;
    }

    uint32_t PassthroughVideoEncoder::monotonic(uint32_t timestamp) {
        if (last_rtp_timestamp_ && static_cast<int32_t>(timestamp - *last_rtp_timestamp_) <= 0) {
            timestamp = *last_rtp_timestamp_ + 1;
        }
        last_rtp_timestamp_ = timestamp;
        return timestamp;
    }

    bool PassthroughVideoEncoder::compatible(const utils::encoded::EncodedFrame& frame) const {
        return !bitrate_low_ && !reordered_ && !rate_limited_ && profile_issue_.empty() && frame.frame_data.codec == codec_ && frame.frame_data.width == codec_settings_.width && frame.frame_data.height == codec_settings_.height;
    }

    void PassthroughVideoEncoder::forward(const utils::encoded::EncodedFrame& frame, const webrtc::VideoFrame& input, const uint32_t rtp_timestamp) {
        const bool keyframe = frame.frame_data.keyframe;
        webrtc::EncodedImage image;
        image.SetEncodedData(webrtc::EncodedImageBuffer::Create(frame.payload.data(), frame.payload.size()));
        image._encodedWidth = frame.frame_data.width;
        image._encodedHeight = frame.frame_data.height;
        image._frameType = keyframe ? webrtc::VideoFrameType::kVideoFrameKey : webrtc::VideoFrameType::kVideoFrameDelta;
        image.SetRtpTimestamp(rtp_timestamp);
        image.capture_time_ms_ = frame.frame_data.absolute_capture_timestamp_ms > 0 ? frame.frame_data.absolute_capture_timestamp_ms : input.render_time_ms();
        image.rotation_ = input.rotation();
        image.SetSimulcastIndex(static_cast<int>(top_layer()));
        auto info = CodecSpecific::info(codec_type(codec_), keyframe, frame.frame_data.width, frame.frame_data.height);
        if (svc_controller_) {
            info.generic_frame_info = svc_controller_->OnEncodeDone(svc_controller_->NextFrameConfig(keyframe).front());
            if (keyframe) {
                info.template_structure = svc_controller_->DependencyStructure();
            }
            info.scalability_mode = webrtc::ScalabilityMode::kL1T1;
        }
        callback_->OnEncodedImage(image, &info);
    }

    const ffmpeg::HardwareFrameBuffer* PassthroughVideoEncoder::hardware_buffer(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer) {
#ifndef IS_ANDROID
        return dynamic_cast<const ffmpeg::HardwareFrameBuffer*>(buffer.get());
#else
        return nullptr;
#endif
    }

    bool PassthroughVideoEncoder::downloads(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer) const {
#ifndef IS_ANDROID
        const auto* hardware = hardware_buffer(buffer);
        return hardware && !(hardware->converts_on_gpu() && encoder_->GetEncoderInfo().supports_native_handle);
#else
        return false;
#endif
    }

    size_t PassthroughVideoEncoder::prepared_depth(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer) const {
        if (downloads(buffer)) {
            return kPreparedFrames;
        }
        return hardware_buffer(buffer) ? 1 : 0;
    }

    void PassthroughVideoEncoder::prepare(const webrtc::scoped_refptr<webrtc::VideoFrameBuffer>& buffer) const {
#ifndef IS_ANDROID
        if (const auto* hardware = hardware_buffer(buffer)) {
            const auto scaled = scaled_codec(scale_);
            hardware->prepare(scaled.width, scaled.height, downloads(buffer));
        }
#endif
    }

    void PassthroughVideoEncoder::encode_ready(const webrtc::VideoFrame& frame, const bool key_requested) {
        while (auto output = decoder_.next(!pipelined_)) {
            if (newest_target_ && static_cast<int32_t>(output->target.rtp_timestamp - *newest_target_) <= 0) {
                late_keyframe_ |= output->target.keyframe;
                continue;
            }
            newest_target_ = output->target.rtp_timestamp;
            if (!due(output->target.timestamp_us)) {
                late_keyframe_ |= output->target.keyframe;
                continue;
            }
            pipelined_ = !downloads(output->frame.video_frame_buffer());
            decoded_ = std::move(output->frame);
            encode(frame, output->target.rtp_timestamp, output->target.timestamp_us, output->target.keyframe || key_requested || std::exchange(late_keyframe_, false));
            if (pipelined_) {
                break;
            }
        }
    }

    void PassthroughVideoEncoder::encode(const webrtc::VideoFrame& input, const uint32_t rtp_timestamp, const int64_t timestamp_us, const bool keyframe) {
        if (!decoded_) {
            return;
        }
        const auto buffer = decoded_->video_frame_buffer();
        prepare(buffer);
        prepared_.push_back({*decoded_, {rtp_timestamp, timestamp_us, keyframe}});
        const size_t depth = prepared_depth(buffer);
        while (prepared_.size() > depth) {
            encode_prepared(input, prepared_.front());
            prepared_.pop_front();
        }
    }

    void PassthroughVideoEncoder::encode_prepared(const webrtc::VideoFrame& input, const DecodedOutput& output) {
        auto buffer = output.frame.video_frame_buffer();
        if (const auto scaled = scaled_codec(scale_); buffer->width() != scaled.width || buffer->height() != scaled.height) {
            buffer = buffer->Scale(scaled.width, scaled.height);
        }
        const auto frame = webrtc::VideoFrame::Builder()
                               .set_video_frame_buffer(buffer)
                               .set_rtp_timestamp(monotonic(output.target.rtp_timestamp))
                               .set_timestamp_us(output.target.timestamp_us)
                               .set_rotation(input.rotation())
                               .build();
        const std::vector types(std::max<size_t>(codec_settings_.numberOfSimulcastStreams, 1), output.target.keyframe ? webrtc::VideoFrameType::kVideoFrameKey : webrtc::VideoFrameType::kVideoFrameDelta);
        const int64_t start_us = webrtc::TimeMicros();
        encoder_->Encode(frame, &types);
        if (output.target.keyframe) {
            return;
        }
        const auto elapsed_us = static_cast<double>(webrtc::TimeMicros() - start_us);
        encode_us_ = encode_us_ <= 0 ? elapsed_us : encode_us_ + (elapsed_us - encode_us_) * kEncodeSmoothing;
    }

    bool PassthroughVideoEncoder::ensure_decoder(const models::Codec codec) {
        if (decoder_codec_ == codec && decoder_.active()) {
            return true;
        }
        webrtc::SdpVideoFormat format(codec_name(codec));
        models::VideoAcceleration::from(format_.parameters).apply(format.parameters);
        auto decoder = decoder_factory_->Create(env_, format);
        decoder_codec_ = codec;
        if (!decoder) {
            decoder_.reset(nullptr);
            RTC_LOG(LS_ERROR) << "No decoder available for the source video";
            return false;
        }
        webrtc::VideoDecoder::Settings settings;
        settings.set_codec_type(codec_type(codec));
        settings.set_number_of_cores(static_cast<int>(webrtc::cpu_info::DetectNumberOfCores()));
        settings.set_max_render_resolution({codec_settings_.width, codec_settings_.height});
        if (!decoder->Configure(settings)) {
            decoder_.reset(nullptr);
            return false;
        }
        decoder_.reset(std::move(decoder));
        return true;
    }

    bool PassthroughVideoEncoder::ensure_encoder() {
        if (encoder_initialized_) {
            return true;
        }
        if (!settings_) {
            return false;
        }
        encoder_->RegisterEncodeCompleteCallback(callback_);
        if (const auto scaled = scaled_codec(scale_); encoder_->InitEncode(&scaled, *settings_) != WEBRTC_VIDEO_CODEC_OK) {
            RTC_LOG(LS_ERROR) << "Unable to initialize the fallback video encoder";
            return false;
        }
        if (rates_) {
            encoder_->SetRates(*rates_);
        }
        encoder_initialized_ = true;
        return true;
    }

    void PassthroughVideoEncoder::reset_output() {
        prepared_.clear();
        newest_target_ = std::nullopt;
        last_kept_us_ = std::nullopt;
    }

    int PassthroughVideoEncoder::layer_alignment(const webrtc::VideoCodec& codec) {
        int divisor = 1;
        for (const auto& stream : codec.simulcastStream) {
            if (stream.width > 0) {
                divisor = std::max(divisor, (codec.width + stream.width - 1) / stream.width);
            }
        }
        for (const auto& layer : codec.spatialLayers) {
            if (layer.width > 0) {
                divisor = std::max(divisor, (codec.width + layer.width - 1) / layer.width);
            }
        }
        return 2 * divisor;
    }

    webrtc::VideoCodec PassthroughVideoEncoder::scaled_codec(const size_t scale) const {
        auto codec = codec_settings_;
        if (codec_settings_.width == 0 || codec_settings_.height == 0) {
            return codec;
        }
        const double factor = kScaleEighths[scale] / 8.0 * max_resolution_.factor(codec_settings_.width, codec_settings_.height);
        if (factor >= 1.0) {
            return codec;
        }
        const int alignment = layer_alignment(codec_settings_);
        codec.width = static_cast<uint16_t>(std::max(static_cast<int>(codec_settings_.width * factor) / alignment * alignment, alignment));
        codec.height = static_cast<uint16_t>(std::max(static_cast<int>(codec_settings_.height * factor) / alignment * alignment, alignment));
        for (size_t i = 0; i < std::size(codec.simulcastStream); i++) {
            codec.simulcastStream[i].width = static_cast<uint16_t>(codec.width * codec_settings_.simulcastStream[i].width / codec_settings_.width);
            codec.simulcastStream[i].height = static_cast<uint16_t>(codec.height * codec_settings_.simulcastStream[i].height / codec_settings_.height);
        }
        for (size_t i = 0; i < std::size(codec.spatialLayers); i++) {
            codec.spatialLayers[i].width = static_cast<uint16_t>(codec.width * codec_settings_.spatialLayers[i].width / codec_settings_.width);
            codec.spatialLayers[i].height = static_cast<uint16_t>(codec.height * codec_settings_.spatialLayers[i].height / codec_settings_.height);
        }
        return codec;
    }

    int PassthroughVideoEncoder::affordable_fps(const double bps, const webrtc::VideoCodec& codec) const {
        const double pixels = static_cast<double>(codec.width) * static_cast<double>(codec.height);
        return static_cast<int>(bps / (pixels * kMinBitsPerPixel));
    }

    size_t PassthroughVideoEncoder::affordable_scale(const double bps) const {
        const int smooth = std::min(kSmoothFps, static_cast<int>(codec_settings_.maxFramerate));
        size_t scale = 0;
        while (scale + 1 < kScaleEighths.size() && affordable_fps(bps, scaled_codec(scale)) < smooth) {
            if (const auto next = scaled_codec(scale + 1); std::max(next.width, next.height) < kMinScaledSide) {
                break;
            }
            scale++;
        }
        return scale;
    }

    bool PassthroughVideoEncoder::adapts_resolution() const {
        return adaptive_fps_ && codec_settings_.width > 0 && codec_settings_.height > 0 && webrtc::SimulcastUtility::NumberOfSimulcastStreams(codec_settings_) <= 1;
    }

    void PassthroughVideoEncoder::update_scale(const double bps, const int64_t timestamp_us) {
        if (!adapts_resolution() || bps <= 0) {
            return;
        }
        size_t desired = affordable_scale(bps);
        if (desired < scale_) {
            desired = std::max(affordable_scale(bps / kUpscaleMargin), desired);
        }
        if (desired == scale_) {
            scale_change_us_ = -1;
            return;
        }
        if (scale_change_us_ < 0 || desired != pending_scale_) {
            pending_scale_ = desired;
            scale_change_us_ = timestamp_us;
            return;
        }
        if (timestamp_us - scale_change_us_ >= (desired > scale_ ? kDownscaleHoldUs : kBitrateHoldUs)) {
            scale_change_us_ = -1;
            apply_scale(desired);
        }
    }

    void PassthroughVideoEncoder::apply_scale(const size_t scale) {
        const size_t previous = scale_;
        scale_ = scale;
        const auto scaled = scaled_codec(scale_);
        RTC_LOG(LS_INFO) << "Re-encoding the video at " << scaled.width << "x" << scaled.height << " to fit " << (rates_ ? rates_->bitrate.get_sum_kbps() : 0) << " kbps";
        if (!encoder_initialized_ || !settings_) {
            return;
        }
        if (encoder_->InitEncode(&scaled, *settings_) != WEBRTC_VIDEO_CODEC_OK) {
            const auto kept = scaled_codec(previous);
            RTC_LOG(LS_ERROR) << "Unable to resize the fallback video encoder, keeping " << kept.width << "x" << kept.height;
            scale_ = previous;
            if (encoder_->InitEncode(&kept, *settings_) != WEBRTC_VIDEO_CODEC_OK) {
                encoder_initialized_ = false;
                return;
            }
        }
        if (rates_) {
            encoder_->SetRates(*rates_);
        }
        late_keyframe_ = true;
    }

    size_t PassthroughVideoEncoder::ceil_ratio(const double ratio, const bool raising) {
        return static_cast<size_t>(std::max(1.0, std::ceil(ratio - (raising ? kDecimationTolerance : kDecimationSlack))));
    }

    size_t PassthroughVideoEncoder::round_ratio(const double ratio, const bool raising) {
        return static_cast<size_t>(std::max(1.0, std::floor(ratio + 0.5 + (raising ? -kRoundingBand : kRoundingBand))));
    }

    size_t PassthroughVideoEncoder::needed_decimation(const double source_fps, const bool raising) const {
        size_t needed = 1;
        if (const int fps = static_cast<int>(codec_settings_.maxFramerate); fps > 0) {
            needed = std::max(needed, ceil_ratio(source_fps / fps, raising));
        }
        if (adapts_resolution() && rates_) {
            const int affordable = std::max(affordable_fps(static_cast<double>(rates_->bitrate.get_sum_bps()), scaled_codec(scale_)), kMinAdaptiveFps);
            needed = std::max(needed, round_ratio(source_fps / affordable, raising));
        }
        if (adaptive_fps_ && encode_us_ > 0) {
            needed = std::max(needed, ceil_ratio(source_fps * encode_us_ / (webrtc::kNumMicrosecsPerSec * kEncodeHeadroom), raising));
        }
        return needed;
    }

    void PassthroughVideoEncoder::track_source_interval(const int64_t timestamp_us) {
        if (last_source_us_ >= 0 && timestamp_us > last_source_us_) {
            const auto interval_us = static_cast<double>(timestamp_us - last_source_us_);
            source_interval_us_ = source_interval_us_ <= 0 ? interval_us : source_interval_us_ + (interval_us - source_interval_us_) * kIntervalSmoothing;
        }
        last_source_us_ = timestamp_us;
    }

    void PassthroughVideoEncoder::update_decimation(const double source_fps, const int64_t timestamp_us) {
        if (const size_t raised = needed_decimation(source_fps, true); raised > decimation_) {
            decimation_ = raised;
            decimation_change_us_ = -1;
            return;
        }
        const size_t lowered = needed_decimation(source_fps, false);
        if (lowered >= decimation_) {
            decimation_change_us_ = -1;
            return;
        }
        if (decimation_change_us_ < 0) {
            decimation_change_us_ = timestamp_us;
        } else if (timestamp_us - decimation_change_us_ >= kFpsRaiseHoldUs) {
            decimation_ = lowered;
            decimation_change_us_ = -1;
        }
    }

    bool PassthroughVideoEncoder::due(const int64_t timestamp_us) {
        if (source_interval_us_ <= 0) {
            return true;
        }
        update_decimation(webrtc::kNumMicrosecsPerSec / source_interval_us_, timestamp_us);
        if (last_kept_us_ && timestamp_us >= *last_kept_us_ && static_cast<double>(timestamp_us - *last_kept_us_) < (static_cast<double>(decimation_) - kKeepPhase) * source_interval_us_) {
            return false;
        }
        last_kept_us_ = timestamp_us;
        return true;
    }

    void PassthroughVideoEncoder::detect_reordering(const utils::encoded::EncodedFrame& frame) {
        if (!reordered_ && ((frame.frame_data.codec == models::Codec::H264 && (frame.reordered || has_b_slices(frame.payload))) || (frame.frame_data.codec == models::Codec::H265 && frame.reordered))) {
            reordered_ = true;
        }
    }

    void PassthroughVideoEncoder::detect_profile(const utils::encoded::EncodedFrame& frame) {
        if (!profile_issue_.empty() || !frame.frame_data.keyframe) {
            return;
        }
        if (frame.frame_data.codec == models::Codec::H264) {
            profile_issue_ = h264_profile_issue(frame.payload);
        } else if (frame.frame_data.codec == models::Codec::H265) {
            profile_issue_ = h265_profile_issue(frame.payload);
        } else if (frame.frame_data.codec == models::Codec::VP9) {
            profile_issue_ = vp9_profile_issue(frame.payload);
        }
    }

    std::string PassthroughVideoEncoder::h264_profile_issue(const bytes::binary& payload) {
        for (const auto& index : webrtc::H264::FindNaluIndices(payload)) {
            if (index.payload_size < 2 || webrtc::H264::ParseNaluType(payload[index.payload_start_offset]) != webrtc::H264::NaluType::kSps) {
                continue;
            }
            const uint8_t profile_idc = payload[index.payload_start_offset + 1];
            const auto sps = webrtc::SpsParser::ParseSps(std::span(payload.data() + index.payload_start_offset + 1, index.payload_size - 1));
            if (const bool progressive = !sps || sps->frame_mbs_only_flag; !H264Profile::forwardable(profile_idc, progressive)) {
                return progressive ? "the source uses the H264 " + H264Profile::name(profile_idc) + " profile" : "the source is interlaced";
            }
            return {};
        }
        return {};
    }

    std::string PassthroughVideoEncoder::h265_profile_issue(const bytes::binary& payload) {
        for (const auto& index : webrtc::H265::FindNaluIndices(payload)) {
            if (index.payload_size <= webrtc::H265::kNaluHeaderSize || webrtc::H265::ParseNaluType(payload[index.payload_start_offset]) != webrtc::H265::NaluType::kSps) {
                continue;
            }
            const auto sps = webrtc::H265SpsParser::ParseSps(std::span(payload.data() + index.payload_start_offset + webrtc::H265::kNaluHeaderSize, index.payload_size - webrtc::H265::kNaluHeaderSize));
            if (sps && sps->bit_depth_luma_minus8 != 0) {
                return "the source is " + std::to_string(sps->bit_depth_luma_minus8 + 8) + "-bit H265";
            }
            if (sps && sps->chroma_format_idc != 1) {
                return "the source H265 is not 4:2:0";
            }
            return {};
        }
        return {};
    }

    std::string PassthroughVideoEncoder::vp9_profile_issue(const bytes::binary& payload) {
        const auto header = webrtc::ParseUncompressedVp9Header(payload);
        return header && header->profile != 0 ? "the source uses the VP9 profile " + std::to_string(header->profile) : "";
    }

    bool PassthroughVideoEncoder::mismatched(const utils::encoded::EncodedFrame& frame) const {
        return reordered_ || rate_limited_ || !profile_issue_.empty() || frame.frame_data.codec != codec_ || frame.frame_data.width != codec_settings_.width || frame.frame_data.height != codec_settings_.height;
    }

    std::string PassthroughVideoEncoder::incompatibility(const utils::encoded::EncodedFrame& frame, const bool key_requested) const {
        if (reordered_) {
            return "the source uses B-frames";
        }
        if (!profile_issue_.empty()) {
            return profile_issue_;
        }
        if (rate_limited_) {
            return "the source frame rate is above the requested one";
        }
        if (frame.frame_data.codec != codec_) {
            return "the source is " + codec_name(frame.frame_data.codec) + " while the call uses " + codec_name(codec_);
        }
        if (frame.frame_data.width != codec_settings_.width || frame.frame_data.height != codec_settings_.height) {
            return "the source is " + std::to_string(frame.frame_data.width) + "x" + std::to_string(frame.frame_data.height) + " while the call sends " + std::to_string(codec_settings_.width) + "x" + std::to_string(codec_settings_.height);
        }
        if (bitrate_low_) {
            return "the bandwidth is below the source bitrate";
        }
        return key_requested ? "a viewer requested a keyframe" : "the source frame can't be forwarded";
    }

    bool PassthroughVideoEncoder::has_b_slices(const bytes::binary& payload) {
        for (const auto& index : webrtc::H264::FindNaluIndices(payload)) {
            if (index.payload_size < 2 || webrtc::H264::ParseNaluType(payload[index.payload_start_offset]) != webrtc::H264::NaluType::kSlice) {
                continue;
            }
            const auto rbsp = webrtc::H264::ParseRbsp(payload.data() + index.payload_start_offset + 1, index.payload_size - 1);
            webrtc::BitstreamReader reader(rbsp);
            reader.ReadExponentialGolomb();
            if (const auto slice_type = reader.ReadExponentialGolomb(); reader.Ok() && slice_type % 5 == 1) {
                return true;
            }
        }
        return false;
    }

    bool PassthroughVideoEncoder::h264_referenced(const bytes::binary& payload) {
        bool slices = false;
        for (const auto& index : webrtc::H264::FindNaluIndices(payload)) {
            if (index.payload_size == 0) {
                continue;
            }
            const uint8_t header = payload[index.payload_start_offset];
            const auto type = webrtc::H264::ParseNaluType(header);
            if (type == webrtc::H264::NaluType::kSps || type == webrtc::H264::NaluType::kPps) {
                return true;
            }
            if (type == webrtc::H264::NaluType::kSlice || type == webrtc::H264::NaluType::kIdr) {
                if (header & 0x60) {
                    return true;
                }
                slices = true;
            }
        }
        return !slices;
    }

    bool PassthroughVideoEncoder::h265_referenced(const bytes::binary& payload) {
        bool slices = false;
        for (const auto& index : webrtc::H265::FindNaluIndices(payload)) {
            if (index.payload_size <= webrtc::H265::kNaluHeaderSize) {
                continue;
            }
            const uint8_t* nalu = payload.data() + index.payload_start_offset;
            const auto type = webrtc::H265::ParseNaluType(nalu[0]);
            if (type == webrtc::H265::NaluType::kSps) {
                if (const auto sps = webrtc::H265SpsParser::ParseSps(std::span(nalu + webrtc::H265::kNaluHeaderSize, index.payload_size - webrtc::H265::kNaluHeaderSize))) {
                    top_temporal_layer_ = sps->sps_max_sub_layers_minus1;
                }
                return true;
            }
            if (type == webrtc::H265::NaluType::kVps || type == webrtc::H265::NaluType::kPps) {
                return true;
            }
            if (type < webrtc::H265::NaluType::kVps) {
                const uint32_t temporal_layer = (nalu[1] & 0x07) - 1;
                if (type >= webrtc::H265::NaluType::kBlaWLp || type % 2 || temporal_layer != top_temporal_layer_) {
                    return true;
                }
                slices = true;
            }
        }
        return !slices;
    }

    bool PassthroughVideoEncoder::referenced(const utils::encoded::EncodedFrame& frame) {
        if (frame.frame_data.codec == models::Codec::H264) {
            return h264_referenced(frame.payload);
        }
        if (frame.frame_data.codec == models::Codec::H265) {
            return h265_referenced(frame.payload);
        }
        return true;
    }

    void PassthroughVideoEncoder::decode(const utils::encoded::EncodedFrame& frame, const std::optional<DecodeTarget> target) {
        webrtc::EncodedImage image;
        image.SetEncodedData(webrtc::EncodedImageBuffer::Create(frame.payload.data(), frame.payload.size()));
        image._encodedWidth = frame.frame_data.width;
        image._encodedHeight = frame.frame_data.height;
        image._frameType = frame.frame_data.keyframe ? webrtc::VideoFrameType::kVideoFrameKey : webrtc::VideoFrameType::kVideoFrameDelta;
        image.SetColorSpace(frame.color_space);
        decode_timestamp_ += 3000;
        image.SetRtpTimestamp(decode_timestamp_);
        if (decoder_.decode({std::move(image), target})) {
            warn_skipped();
        }
    }

    void PassthroughVideoEncoder::track_bitrate(const size_t bytes, const int64_t timestamp_us) {
        if (window_start_us_ < 0 || timestamp_us < window_start_us_) {
            window_start_us_ = timestamp_us;
            window_bytes_ = 0;
        }
        window_bytes_ += bytes;
        if (const auto elapsed = timestamp_us - window_start_us_; elapsed >= kBitrateWindowUs) {
            source_bps_ = static_cast<double>(window_bytes_) * 8 * 1000000 / static_cast<double>(elapsed);
            window_start_us_ = timestamp_us;
            window_bytes_ = 0;
        }
    }

    void PassthroughVideoEncoder::update_bitrate_state(const double available_bps, const int64_t timestamp_us) {
        if (source_bps_ <= 0) {
            return;
        }
        const bool low = available_bps < source_bps_ * kLowBitrateRatio;
        if (const bool recovered = available_bps >= source_bps_ * kRecoveredBitrateRatio; (!bitrate_low_ && low) || (bitrate_low_ && recovered)) {
            if (bitrate_change_us_ < 0) {
                bitrate_change_us_ = timestamp_us;
            } else if (timestamp_us - bitrate_change_us_ >= kBitrateHoldUs) {
                bitrate_low_ = !bitrate_low_;
                bitrate_change_us_ = -1;
                RTC_LOG(LS_INFO) << (bitrate_low_ ? "Bandwidth below the source bitrate, encoding the video" : "Bandwidth recovered, forwarding the encoded video from the next keyframe");
            }
        } else {
            bitrate_change_us_ = -1;
        }
    }

    void PassthroughVideoEncoder::SetRates(const RateControlParameters& parameters) {
        rates_ = parameters;
        if (encoder_initialized_) {
            encoder_->SetRates(parameters);
        }
        const int64_t now = env_.clock().TimeInMicroseconds();
        update_scale(static_cast<double>(parameters.bitrate.get_sum_bps()), now);
        update_bitrate_state(static_cast<double>(parameters.bandwidth_allocation.bps()), now);
    }

    void PassthroughVideoEncoder::OnPacketLossRateUpdate(const float packet_loss_rate) {
        encoder_->OnPacketLossRateUpdate(packet_loss_rate);
    }

    void PassthroughVideoEncoder::OnRttUpdate(const int64_t rtt_ms) {
        encoder_->OnRttUpdate(rtt_ms);
    }

    void PassthroughVideoEncoder::OnLossNotification(const LossNotification& loss_notification) {
        encoder_->OnLossNotification(loss_notification);
    }

    webrtc::VideoEncoder::EncoderInfo PassthroughVideoEncoder::GetEncoderInfo() const {
        auto info = encoder_->GetEncoderInfo();
        info.implementation_name = mode_ == Mode::Forward ? "passthrough without re-encoding" : info.implementation_name;
        info.has_trusted_rate_controller = true;
        info.scaling_settings = ScalingSettings::kOff;
        info.requested_resolution_alignment = 1;
        info.apply_alignment_to_all_simulcast_layers = false;
        return info;
    }

    size_t PassthroughVideoEncoder::top_layer() const {
        return codec_settings_.numberOfSimulcastStreams > 1 ? codec_settings_.numberOfSimulcastStreams - 1 : 0;
    }

    models::Codec PassthroughVideoEncoder::codec_from_name(const std::string& name) {
        if (name == webrtc::kVp8CodecName) {
            return models::Codec::VP8;
        }
        if (name == webrtc::kVp9CodecName) {
            return models::Codec::VP9;
        }
        if (name == webrtc::kAv1CodecName) {
            return models::Codec::AV1;
        }
        if (name == webrtc::kH265CodecName) {
            return models::Codec::H265;
        }
        return models::Codec::H264;
    }

    webrtc::VideoCodecType PassthroughVideoEncoder::codec_type(const models::Codec codec) {
        switch (codec) {
        case models::Codec::VP8:
            return webrtc::kVideoCodecVP8;
        case models::Codec::VP9:
            return webrtc::kVideoCodecVP9;
        case models::Codec::AV1:
            return webrtc::kVideoCodecAV1;
        case models::Codec::H265:
            return webrtc::kVideoCodecH265;
        default:
            return webrtc::kVideoCodecH264;
        }
    }

    std::string PassthroughVideoEncoder::codec_name(const models::Codec codec) {
        switch (codec) {
        case models::Codec::VP8:
            return webrtc::kVp8CodecName;
        case models::Codec::VP9:
            return webrtc::kVp9CodecName;
        case models::Codec::AV1:
            return webrtc::kAv1CodecName;
        case models::Codec::H265:
            return webrtc::kH265CodecName;
        default:
            return webrtc::kH264CodecName;
        }
    }

} // wrtc::video_factory
