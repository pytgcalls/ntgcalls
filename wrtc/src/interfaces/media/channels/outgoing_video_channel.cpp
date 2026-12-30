//
// Created by Lauren on 02/04/24.
//

#include <algorithm>
#include <array>
#include <set>
#include <absl/strings/match.h>
#include <api/video/builtin_video_bitrate_allocator_factory.h>
#include <media/base/media_constants.h>
#include <wrtc/interfaces/native_connection.hpp>
#include <wrtc/interfaces/media/channels/outgoing_video_channel.hpp>
#include <wrtc/video_factory/passthrough/passthrough_video_encoder.hpp>

constexpr std::array kGroupPassthroughCodecs = {
    wrtc::models::Codec::VP8,
    wrtc::models::Codec::H264,
    wrtc::models::Codec::VP9,
};

namespace wrtc::interfaces::media::channels {
    std::vector<std::string> OutgoingVideoChannel::preferred_codecs(const models::VideoEncoding& encoding, const std::vector<webrtc::Codec>& codecs, const std::map<int32_t, FrameTransformer::PayloadType>& payload_type_mapping, const bool encrypted, const bool negotiated) {
        std::vector<std::string> preferences;
        if (encoding.codec && (negotiated || std::ranges::find(kGroupPassthroughCodecs, *encoding.codec) != kGroupPassthroughCodecs.end())) {
            const auto source = video_factory::PassthroughVideoEncoder::codec_name(*encoding.codec);
            for (const auto& codec : codecs) {
                if (absl::EqualsIgnoreCase(codec.name, source) && (!encrypted || payload_type_mapping.contains(codec.id))) {
                    preferences.push_back(codec.name);
                    break;
                }
            }
        }
        preferences.emplace_back(webrtc::kH265CodecName);
        preferences.emplace_back(webrtc::kH264CodecName);
        return preferences;
    }

    void OutgoingVideoChannel::cap_bitrate(webrtc::RtpParameters& parameters, const int max_bitrate) {
        if (parameters.encodings.empty()) {
            return;
        }
        int lower_sum = 0;
        for (size_t i = 0; i + 1 < parameters.encodings.size(); i++) {
            const int layer = std::max(std::min(kLowerLayerMaxBitrates[std::min(i, kLowerLayerMaxBitrates.size() - 1)], max_bitrate / 2 - lower_sum), 0);
            parameters.encodings[i].max_bitrate_bps = layer;
            lower_sum += layer;
        }
        parameters.encodings.back().max_bitrate_bps = max_bitrate - lower_sum;
    }

    bool OutgoingVideoChannel::sends_single_layer(const std::vector<webrtc::Codec>& codecs, const models::VideoEncoding& encoding) {
        return encoding.passthrough && !codecs.empty() && absl::EqualsIgnoreCase(codecs.front().name, webrtc::kVp9CodecName);
    }

    std::vector<models::SsrcGroup> OutgoingVideoChannel::sent_groups(const models::MediaContent& media_content, const bool single_layer) {
        if (!single_layer) {
            return media_content.ssrc_groups;
        }
        std::vector<models::SsrcGroup> groups;
        for (const auto& group : media_content.ssrc_groups) {
            if (group.semantics != webrtc::kSimSsrcGroupSemantics && !group.ssrcs.empty() && group.ssrcs.front() == media_content.ssrc) {
                groups.push_back(group);
            }
        }
        return groups.empty() ? media_content.ssrc_groups : groups;
    }

    std::vector<webrtc::RtpExtension> OutgoingVideoChannel::video_extensions(const std::vector<webrtc::RtpExtension>& extensions, const std::vector<webrtc::Codec>& codecs, const bool negotiated) {
        if (negotiated || codecs.empty() || !absl::EqualsIgnoreCase(codecs.front().name, webrtc::kAv1CodecName)) {
            return extensions;
        }
        const bool present = std::ranges::any_of(extensions, [](const webrtc::RtpExtension& extension) {
            return extension.uri == webrtc::RtpExtension::kDependencyDescriptorUri || extension.id == webrtc::RtpHeaderExtensionId(kDependencyDescriptorDefaultId);
        });
        if (present) {
            return extensions;
        }
        auto result = extensions;
        result.emplace_back(webrtc::RtpExtension::kDependencyDescriptorUri, webrtc::RtpHeaderExtensionId(kDependencyDescriptorDefaultId));
        return result;
    }

    OutgoingVideoChannel::OutgoingVideoChannel(
        webrtc::Call* call,
        ChannelManager* channel_manager,
        video_factory::PassthroughEncoderFactory* encoder_factory,
        webrtc::RtpTransport* rtp_transport,
        const models::MediaContent& media_content,
        utils::SafeThread& network_thread,
        LocalVideoAdapter* sink,
        const std::map<int32_t, FrameTransformer::PayloadType>& payload_type_mapping,
        E2EEncryptor* encryptor,
        const models::VideoEncoding& encoding,
        const bool negotiated
    ): ssrc_(media_content.ssrc), network_thread_(network_thread), sink_(sink), encoding_(encoding), encoder_factory_(encoder_factory) {
        webrtc::VideoOptions video_options;
        video_options.is_screencast = media_content.is_screen_cast();
        bitrate_allocator_factory_ = webrtc::CreateBuiltinVideoBitrateAllocatorFactory();
        channel_ = channel_manager->create_video_channel(
            call,
            webrtc::MediaConfig(),
            std::to_string(ssrc_),
            false,
            NativeNetworkInterface::get_default_crypto_options(),
            video_options,
            bitrate_allocator_factory_.get()
        );
        network_thread.BlockingCall([&] {
            channel_->SetRtpTransport(rtp_transport);
        });
        std::vector<webrtc::Codec> unsorted_codecs;
        for (const auto& [id, name, clockrate, channels, feedback_types, parameters] : media_content.payload_types) {
            webrtc::Codec codec = webrtc::CreateVideoCodec(id, name);
            for (const auto& [fst, snd] : parameters) {
                codec.SetParam(fst, snd);
            }
            for (const auto& [type, subtype] : feedback_types) {
                codec.AddFeedbackParam(webrtc::FeedbackParam(type, subtype));
            }
            if (encoding.passthrough) {
                if (!queue_id_) {
                    queue_id_ = encoder_factory_->register_queue(encoding.passthrough);
                }
                codec.SetParam(video_factory::PassthroughEncoderFactory::kPassthroughParam, std::to_string(*queue_id_));
                encoding.max_resolution.apply(codec.params);
            }
            encoding.acceleration.apply(codec.params);
            if (encoding.max_bitrate) {
                codec.SetParam(webrtc::kCodecParamMaxBitrate, std::to_string(*encoding.max_bitrate / 1000));
            }
            codec.SetParam(webrtc::kCodecParamStartBitrate, std::to_string(std::min(kStartBitrate, encoding.max_bitrate.value_or(kStartBitrate)) / 1000));
            unsorted_codecs.push_back(std::move(codec));
        }
        const auto codec_preferences = preferred_codecs(encoding, unsorted_codecs, payload_type_mapping, encryptor != nullptr, negotiated);
        std::vector<webrtc::Codec> codecs;
        for (const auto& name : codec_preferences) {
            for (const auto& codec : unsorted_codecs) {
                if (codec.name == name) {
                    codecs.push_back(codec);
                }
            }
        }
        for (const auto& codec : unsorted_codecs) {
            if (std::ranges::find(codecs, codec) == codecs.end()) {
                codecs.push_back(codec);
            }
        }

        const bool single_layer = sends_single_layer(codecs, encoding);
        const auto rtp_extensions = video_extensions(media_content.rtp_extensions, codecs, negotiated);
        auto outgoing_video_description = std::make_unique<webrtc::VideoContentDescription>();
        for (const auto& rtp_extension : rtp_extensions) {
            outgoing_video_description->AddRtpHeaderExtension(rtp_extension);
        }
        outgoing_video_description->set_rtcp_mux(true);
        outgoing_video_description->set_rtcp_reduced_size(true);
        outgoing_video_description->set_direction(webrtc::RtpTransceiverDirection::kSendOnly);
        outgoing_video_description->set_codecs(codecs);
        outgoing_video_description->set_bandwidth(-1);
        webrtc::StreamParams video_send_stream_params;
        for (const auto& [semantics, ssrcs] : sent_groups(media_content, single_layer)) {
            for (const auto ssrc : ssrcs) {
                if (!video_send_stream_params.has_ssrc(ssrc)) {
                    video_send_stream_params.ssrcs.push_back(ssrc);
                }
            }
            webrtc::SsrcGroup mapped_group(semantics, ssrcs);
            video_send_stream_params.ssrc_groups.push_back(std::move(mapped_group));
        }
        video_send_stream_params.cname = "cname";
        outgoing_video_description->AddStream(video_send_stream_params);

        auto incoming_video_description = std::make_unique<webrtc::VideoContentDescription>();
        for (const auto& rtp_extension : rtp_extensions) {
            incoming_video_description->AddRtpHeaderExtension(webrtc::RtpExtension(rtp_extension.uri, rtp_extension.id));
        }
        incoming_video_description->set_rtcp_mux(true);
        incoming_video_description->set_rtcp_reduced_size(true);
        incoming_video_description->set_direction(webrtc::RtpTransceiverDirection::kRecvOnly);
        incoming_video_description->set_codecs(codecs);
        incoming_video_description->set_bandwidth(-1);
        network_thread.BlockingCall([&] {
            channel_->rtp_transport()->SetActivePayloadTypeDemuxing(false);
            channel_->SetLocalContent(outgoing_video_description.get(), webrtc::SdpType::kOffer);
            channel_->SetRemoteContent(incoming_video_description.get(), webrtc::SdpType::kAnswer);
        });
        channel_->Enable(true);
        set_enabled(true);
        network_thread.BlockingCall([&] {
            webrtc::RtpParameters rtp_parameters = channel_->video_media_send_channel()->GetRtpSendParameters(ssrc_);
            rtp_parameters.degradation_preference = webrtc::DegradationPreference::MAINTAIN_RESOLUTION;
            if (encoding.max_bitrate) {
                cap_bitrate(rtp_parameters, static_cast<int>(*encoding.max_bitrate));
            } else if (single_layer) {
                cap_bitrate(rtp_parameters, kSingleLayerMaxBitrate);
            }
            channel_->video_media_send_channel()->SetRtpSendParameters(ssrc_, rtp_parameters);

            if (encryptor) {
                std::set<uint32_t> transformer_ssrcs;
                transformer_ssrcs.insert(ssrc_);
                for (const auto& [semantics, ssrcs] : media_content.ssrc_groups) {
                    if (semantics == "SIM") {
                        for (const auto& ssrc : ssrcs) {
                            transformer_ssrcs.insert(ssrc);
                        }
                    }
                }
                for (const auto& ssrc : transformer_ssrcs) {
                    channel_->video_media_send_channel()->SetEncoderToPacketizerFrameTransformer(
                        ssrc,
                        webrtc::make_ref_counted<FrameTransformer>(
                            true,
                            encryptor,
                            int64_t(),
                            payload_type_mapping,
                            nullptr,
                            nullptr
                        )
                    );
                }
            }
        });
    }

    OutgoingVideoChannel::~OutgoingVideoChannel() {
        channel_->Enable(false);
        network_thread_.BlockingCall([&] {
            channel_->SetRtpTransport(nullptr);
        });
        network_thread_.BlockingCall([&] {
            channel_ = nullptr;
            bitrate_allocator_factory_ = nullptr;
        });
        sink_ = nullptr;
        if (queue_id_) {
            encoder_factory_->unregister_queue(*queue_id_);
        }
    }

    void OutgoingVideoChannel::set_enabled(const bool enable) const {
        channel_->Enable(enable);
        network_thread_.BlockingCall([&] {
            channel_->video_media_send_channel()->SetVideoSend(ssrc_, nullptr, enable ? sink_ : nullptr);
        });
    }

    uint32_t OutgoingVideoChannel::ssrc() const {
        return ssrc_;
    }

    models::VideoEncoding OutgoingVideoChannel::encoding() const {
        return encoding_;
    }
} // wrtc::interfaces::media::channels
