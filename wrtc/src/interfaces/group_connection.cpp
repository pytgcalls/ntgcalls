//
// Created by Lauren on 01/10/24.
//

#include <algorithm>
#include <random>
#include <absl/strings/match.h>
#include <media/base/media_constants.h>
#include <modules/rtp_rtcp/source/rtp_header_extensions.h>
#include <p2p/base/dtls_transport.h>
#include <p2p/client/basic_port_allocator.h>
#include <rtc_base/time_utils.h>
#include <wrtc/exceptions.hpp>
#include <wrtc/interfaces/group_connection.hpp>
#include <wrtc/models/simulcast_layer.hpp>

namespace wrtc::interfaces {
    GroupConnection::GroupConnection(const bool is_presentation, const bool is_conference):
    is_presentation_(is_presentation),
    is_conference_(is_conference) {}

    void GroupConnection::open() {
        init_connection(true);
        generate_ssrcs();
        begin_audio_channel_cleanup_timer();
    }

    void GroupConnection::generate_ssrcs() {
        auto generator = std::mt19937(std::random_device()());
        auto distribution = std::uniform_int_distribution<uint32_t>();
        do {
            outgoing_audio_ssrc_ = distribution(generator) & 0x7fffffffU;
        } while (!outgoing_audio_ssrc_);
        outgoing_video_ssrc_ = outgoing_audio_ssrc_ + 1;
        int num_video_simulcast_layers = 3;
        if (is_conference_) {
            num_video_simulcast_layers = 1;
        } else if (is_presentation_) {
            num_video_simulcast_layers = 2;
        }
        std::vector<models::SimulcastLayer> outgoing_video_ssrcs;
        outgoing_video_ssrcs.reserve(num_video_simulcast_layers);
        for (int layer_index = 0; layer_index < num_video_simulcast_layers; layer_index++) {
            outgoing_video_ssrcs.emplace_back(outgoing_video_ssrc_ + layer_index * 2 + 0, outgoing_video_ssrc_ + layer_index * 2 + 1);
        }
        std::vector<uint32_t> simulcast_group_ssrcs;
        std::vector<webrtc::SsrcGroup> fid_groups;
        for (const auto& layer : outgoing_video_ssrcs) {
            simulcast_group_ssrcs.push_back(layer.ssrc);
            const webrtc::SsrcGroup fid_group(webrtc::kFidSsrcGroupSemantics, {layer.ssrc, layer.fid_ssrc});
            fid_groups.push_back(fid_group);
        }

        if (simulcast_group_ssrcs.size() > 1) {
            models::SsrcGroup simulcast_group;
            simulcast_group.semantics = "SIM";
            simulcast_group.ssrcs = simulcast_group_ssrcs;
            outgoing_video_ssrc_groups_.push_back(simulcast_group);
        }

        for (const auto& fid_group : fid_groups) {
            models::SsrcGroup payload_fid_group;
            payload_fid_group.semantics = "FID";
            payload_fid_group.ssrcs = fid_group.ssrcs;
            outgoing_video_ssrc_groups_.push_back(payload_fid_group);
        }
    }

    void GroupConnection::state_updated(const bool is_connected) {
        if (is_rtc_connected_ == is_connected) {
            return;
        }
        is_rtc_connected_ = is_connected;
        update_is_connected();
    }

    int GroupConnection::candidate_pool_size() const {
        return 2;
    }

    void GroupConnection::set_port_allocator_flags(webrtc::BasicPortAllocator* port_allocator) {
        uint32_t flags = port_allocator->flags();
        flags |=
            webrtc::PORTALLOCATOR_ENABLE_IPV6 |
            webrtc::PORTALLOCATOR_ENABLE_IPV6_ON_WIFI;
        port_allocator->set_flags(flags);
    }

    void GroupConnection::start() {
        transport_channel_->MaybeStartGathering();
        restart_data_channel();
    }

    void GroupConnection::restart_data_channel() {
        data_channel_interface_ = std::make_unique<SctpDataChannelProviderInterfaceImpl>(
            environment(),
            dtls_transport_.get(),
            true,
            network_thread()
        );

        const std::weak_ptr weak(shared_from_this());
        data_channel_interface_->on_message_received([weak](const bytes::binary& data) {
            const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
            if (!strong) {
                return;
            }
            (void) strong->data_channel_message_callback_(data);
        });

        data_channel_interface_->on_state_changed([weak](const bool is_open) {
            const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
            if (!strong) {
                return;
            }
            if (!strong->data_channel_open_ && is_open) {
                strong->data_channel_open_ = true;
                (void) strong->data_channel_opened_callback_();
            } else {
                strong->data_channel_open_ = false;
            }
        });

        data_channel_interface_->update_is_connected(connected_);
    }

    std::string GroupConnection::get_join_payload() {
        RTC_LOG(LS_VERBOSE) << "Asking for join payload";
        const std::weak_ptr weak(shared_from_this());
        return network_thread().BlockingCall([weak] {
            const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
            if (!strong) {
                return std::string();
            }
            RTC_LOG(LS_VERBOSE) << "Generating join payload";
            const auto fingerprint = strong->local_fingerprint();
            utils::json json_res = {
                {"ufrag", strong->local_parameters_.ufrag},
                {"pwd", strong->local_parameters_.pwd},
                {"fingerprints",
                 {{{"hash", fingerprint->algorithm},
                   {"setup", "passive"},
                   {"fingerprint", fingerprint->GetRfc4572Fingerprint()}}}},
                {"ssrc", *reinterpret_cast<const int32_t*>(&strong->outgoing_audio_ssrc_)},
                {"ssrc-groups", utils::json::array()}
            };
            for (const auto& [semantics, sources] : strong->outgoing_video_ssrc_groups_) {
                std::vector<int32_t> signed_sources;
                signed_sources.reserve(sources.size());
                for (const auto source : sources) {
                    signed_sources.push_back(*reinterpret_cast<const int32_t*>(&source));
                }
                json_res["ssrc-groups"].push_back({
                    {"sources", signed_sources},
                    {"semantics", semantics},
                });
            }
            RTC_LOG(LS_VERBOSE) << "Join payload generated";
            return json_res.dump();
        });
    }

    void GroupConnection::add_ice_candidate(const models::IceCandidate& raw_candidate) const {
        const auto candidate = parse_ice_candidate(raw_candidate)->candidate();
        const std::weak_ptr weak(shared_from_this());
        network_thread().PostTask([weak, candidate] {
            const auto strong = std::static_pointer_cast<const GroupConnection>(weak.lock());
            if (!strong || strong->closed_) {
                return;
            }
            strong->transport_channel_->AddRemoteCandidate(candidate);
        });
    }

    void GroupConnection::set_remote_params(models::PeerIceParameters remote_ice_parameters, std::unique_ptr<webrtc::SSLFingerprint> fingerprint) {
        const std::weak_ptr weak(shared_from_this());
        network_thread().PostTask([weak, remote_ice_parameters = std::move(remote_ice_parameters), fingerprint = std::move(fingerprint)] {
            const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
            if (!strong || strong->closed_) {
                return;
            }
            strong->remote_parameters_ = remote_ice_parameters;
            const webrtc::IceParameters parameters(
                remote_ice_parameters.ufrag,
                remote_ice_parameters.pwd,
                true
            );
            strong->transport_channel_->SetRemoteIceParameters(parameters);
            if (fingerprint) {
                strong->dtls_transport_->SetRemoteParameters(fingerprint->algorithm, fingerprint->digest.data(), fingerprint->digest.size(), std::nullopt);
            }
        });
    }

    void GroupConnection::connect_media_stream() {
        const auto stream = media_stream();
        if (!stream) {
            throw RTCException("MTProto stream not initialized");
        }
        stream->connect();

        const std::weak_ptr weak(shared_from_this());
        network_thread().PostDelayedTask(
            [weak] {
                const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
                if (!strong) {
                    return;
                }
                strong->is_stream_connected_ = true;
                strong->update_is_connected();
            },
            webrtc::TimeDelta::Millis(500)
        );
    }

    void GroupConnection::set_connection_mode(const ConnectionMode kind) {
        connection_mode_ = kind;
        const std::weak_ptr weak(shared_from_this());
        switch (kind) {
        case ConnectionMode::Rtc:
            if (media_stream()) {
                RTC_LOG(LS_INFO) << "Migrating to RTC connection";
                close_media_stream();
                already_connected_ = false;
                if (const auto audio_sink = remote_audio_sink_.lock()) {
                    audio_sink->update_audio_source_count(0);
                }
                remote_screen_cast_sink_.reset();
            }
            network_thread().PostTask([weak] {
                const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
                if (!strong) {
                    return;
                }
                strong->start();
            });
            break;
        case ConnectionMode::Stream:
        case ConnectionMode::Rtmp: {
                auto stream = std::make_shared<mtproto::MTProtoStream>(signaling_thread(), connection_mode_ == ConnectionMode::Rtmp);
                stream->on_audio_frame([weak](std::unique_ptr<models::AudioFrame> frame) {
                    const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
                    if (!strong) {
                        return;
                    }
                    if (const auto audio_sink = strong->remote_audio_sink_.lock()) {
                        audio_sink->send_data(std::move(frame));
                    }
                });
                stream->on_video_frame([weak](const uint32_t ssrc, const bool is_presentation, std::unique_ptr<webrtc::VideoFrame> frame) {
                    const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
                    if (!strong) {
                        return;
                    }
                    if (is_presentation) {
                        if (const auto video_sink = strong->remote_screen_cast_sink_.lock()) {
                            video_sink->send_frame(ssrc, std::move(frame));
                        }
                    } else {
                        if (const auto video_sink = strong->remote_video_sink_.lock()) {
                            video_sink->send_frame(ssrc, std::move(frame));
                        }
                    }
                });
                stream->on_update_audio_source_count([weak](const int count) {
                    const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
                    if (!strong) {
                        return;
                    }
                    if (const auto audio_sink = strong->remote_audio_sink_.lock()) {
                        audio_sink->update_audio_source_count(count);
                    }
                });
                {
                    const std::lock_guard lock(stream_mutex_);
                    mtproto_stream_ = std::move(stream);
                }
                break;
        }
        default:
            throw RTCException("Invalid connection mode");
        }
        update_is_connected();
    }

    void GroupConnection::send_broadcast_part(const int64_t segment_id, const int32_t part_id, const models::MediaSegment::Part::Status status, const bool quality_update, const std::optional<bytes::binary>& data) const {
        if (const auto stream = media_stream()) {
            stream->send_broadcast_part(segment_id, part_id, status, quality_update, data);
        } else {
            throw RTCException("MTProto stream not initialized");
        }
    }

    void GroupConnection::on_request_broadcast_part(const std::function<void(models::SegmentPartRequest)>& callback) const {
        if (const auto stream = media_stream()) {
            stream->on_request_broadcast_part(callback);
        } else {
            throw RTCException("MTProto stream not initialized");
        }
    }

    void GroupConnection::send_broadcast_timestamp(const int64_t timestamp) const {
        if (const auto stream = media_stream()) {
            stream->send_broadcast_timestamp(timestamp);
        } else {
            throw RTCException("MTProto stream not initialized");
        }
    }

    void GroupConnection::on_request_broadcast_timestamp(const std::function<void()>& callback) const {
        if (const auto stream = media_stream()) {
            stream->on_request_broadcast_time(callback);
        } else {
            throw RTCException("MTProto stream not initialized");
        }
    }

    void GroupConnection::update_is_connected() {
        if (closed_) {
            return;
        }
        bool is_effectively_connected = false;
        switch (connection_mode_) {
        case ConnectionMode::Rtc:
            is_effectively_connected = is_rtc_connected_;
            break;
        case ConnectionMode::Stream:
        case ConnectionMode::Rtmp:
            is_effectively_connected = is_stream_connected_;
            break;
        default:
            break;
        }
        if (is_effectively_connected != last_effectively_connected_) {
            last_effectively_connected_ = is_effectively_connected;
            const std::weak_ptr weak(shared_from_this());
            signaling_thread().PostTask([weak, new_value = is_effectively_connected ? ConnectionState::Connected : ConnectionState::Connecting] {
                const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
                if (!strong) {
                    return;
                }
                strong->current_state_ = new_value;
                (void) strong->connection_change_callback_(new_value, strong->already_connected_);
                if (new_value == ConnectionState::Connected && !strong->already_connected_) {
                    strong->already_connected_ = true;
                }
            });
        }
    }

    void GroupConnection::rtp_packet_received(const webrtc::RtpPacketReceived& packet) {
        if (is_presentation_) {
            // TODO: Support for system audio
            return;
        }
        const std::string endpoint = std::to_string(packet.Ssrc());
        if (packet.HasExtension(webrtc::kRtpExtensionAudioLevel)) {
            webrtc::AudioLevel audio_level;
            if (packet.GetExtension<webrtc::AudioLevelExtension>(&audio_level)) {
                if (incoming_audio_channels_.contains(endpoint)) incoming_audio_channels_[endpoint]->update_activity();
            }
        }

        if (packet.PayloadType() != 111) {
            return;
        }

        if (const auto it = incoming_audio_channels_.find(endpoint); it != incoming_audio_channels_.end()) {
            it->second->update_activity();
            return;
        }

        if (!is_conference_) {
            add_incoming_audio(0, packet.Ssrc(), endpoint);
            return;
        }

        if (const auto it = audio_ssrc_to_user_id_.find(packet.Ssrc()); it != audio_ssrc_to_user_id_.end()) {
            add_incoming_audio(it->second, packet.Ssrc(), endpoint);
            return;
        }

        if (pending_audio_ssrcs_.insert(packet.Ssrc()).second) {
            RTC_LOG(LS_INFO) << "Unknown audio ssrc " << packet.Ssrc() << ", requesting participants";
        } else if (webrtc::TimeMillis() - last_participants_request_ < 5000) {
            return;
        }
        last_participants_request_ = webrtc::TimeMillis();
        models::ParticipantsRequest request;
        request.ssrcs.assign(pending_audio_ssrcs_.begin(), pending_audio_ssrcs_.end());
        (void) request_participants_callback_(std::move(request));
    }

    void GroupConnection::create_channels() {
        create_channels(media_config_);
    }

    void GroupConnection::create_channels(const ResponsePayload::Media& media) {
        const std::weak_ptr weak(shared_from_this());
        network_thread().BlockingCall([weak, &media] {
            const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
            if (!strong) {
                return;
            }
            strong->media_config_ = media;
            for (const auto& payload_type : media.video_payload_types) {
                if (absl::EqualsIgnoreCase(payload_type.name, webrtc::kH264CodecName)) {
                    strong->payload_type_mapping_[payload_type.id] = media::FrameTransformer::PayloadType::H264;
                } else if (absl::EqualsIgnoreCase(payload_type.name, webrtc::kVp8CodecName)) {
                    strong->payload_type_mapping_[payload_type.id] = media::FrameTransformer::PayloadType::VP8;
                } else {
                    strong->payload_type_mapping_.erase(payload_type.id);
                }
            }
            for (const auto& payload_type : media.audio_payload_types) {
                if (absl::EqualsIgnoreCase(payload_type.name, webrtc::kOpusCodecName)) {
                    strong->payload_type_mapping_[payload_type.id] = media::FrameTransformer::PayloadType::Opus;
                }
            }
        });
        if (audio_channel_ && (audio_channel_->ssrc() != outgoing_audio_ssrc_ || audio_channel_->encoding() != audio_encoding_)) {
            audio_channel_ = nullptr;
        }
        models::MediaContent audio_content;
        audio_content.ssrc = outgoing_audio_ssrc_;
        audio_content.rtp_extensions = media.audio_rtp_extensions;
        audio_content.payload_types = media.audio_payload_types;

        if (!audio_channel_) {
            audio_channel_ = std::make_unique<media::channels::OutgoingAudioChannel>(
                call_.get(),
                channel_manager_.get(),
                factory_->audio_encoder_factory(),
                dtls_srtp_transport_.get(),
                audio_content,
                network_thread(),
                &audio_sink_,
                payload_type_mapping_,
                encryptor_,
                nullptr,
                audio_encoding_
            );
        }

        if (video_channel_ && (video_channel_->ssrc() != outgoing_video_ssrc_ || video_channel_->encoding() != video_encoding_)) {
            video_channel_ = nullptr;
        }

        models::MediaContent video_content;
        video_content.ssrc = outgoing_video_ssrc_;
        video_content.ssrc_groups = outgoing_video_ssrc_groups_;
        video_content.rtp_extensions = media.video_rtp_extensions;
        video_content.payload_types = media.video_payload_types;

        if (!video_channel_) {
            video_channel_ = std::make_unique<media::channels::OutgoingVideoChannel>(
                call_.get(),
                channel_manager_.get(),
                factory_->video_encoder_factory(),
                dtls_srtp_transport_.get(),
                video_content,
                network_thread(),
                &video_sink_,
                payload_type_mapping_,
                encryptor_,
                video_encoding_,
                false
            );
        }
    }

    void GroupConnection::update_audio_ssrc_mappings(const std::vector<models::SsrcMapping>& audio_ssrcs) {
        const std::weak_ptr weak(shared_from_this());
        network_thread().BlockingCall([weak, audio_ssrcs] {
            const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
            if (!strong) {
                return;
            }
            strong->audio_ssrc_to_user_id_.clear();
            for (const auto& [user_id, ssrc] : audio_ssrcs) {
                strong->audio_ssrc_to_user_id_[ssrc] = user_id;
                if (const auto endpoint = std::to_string(ssrc); strong->pending_audio_ssrcs_.erase(ssrc) && !strong->incoming_audio_channels_.contains(endpoint)) {
                    strong->add_incoming_audio(user_id, ssrc, endpoint);
                }
            }
        });
    }

    uint32_t GroupConnection::add_incoming_video(const int64_t user_id, const std::string& endpoint, const std::vector<models::SsrcGroup>& ssrc_groups) {
        if (std::ranges::all_of(ssrc_groups, [](const models::SsrcGroup& group) { return group.ssrcs.empty(); })) {
            RTC_LOG(LS_WARNING) << "Ignoring incoming video " << endpoint << " without ssrcs";
            return 0;
        }
        const std::weak_ptr weak(shared_from_this());
        return network_thread().BlockingCall([weak, user_id, endpoint, ssrc_groups]() -> uint32_t {
            const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
            if (!strong) {
                return 0;
            }
            {
                const std::lock_guard lock(strong->mutex_);
                if (strong->pending_content_.contains(endpoint)) {
                    return 0;
                }
            }
            models::MediaContent media_content;
            media_content.type = models::MediaContent::Type::Video;
            media_content.user_id = user_id;
            media_content.ssrc_groups = ssrc_groups;
            media_content.payload_types = strong->media_config_.video_payload_types;
            media_content.rtp_extensions = strong->media_config_.video_rtp_extensions;
            if (const auto stream = strong->media_stream()) {
                stream->add_incoming_video(
                    endpoint,
                    media_content.main_ssrc(),
                    media_content.is_screen_cast()
                );
            } else {
                strong->add_incoming_smart_source(endpoint, media_content);
            }
            return media_content.main_ssrc();
        });
    }

    bool GroupConnection::remove_incoming_video(const std::string& endpoint) {
        const std::weak_ptr weak(shared_from_this());
        return network_thread().BlockingCall([weak, endpoint] {
            const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
            if (!strong) {
                return false;
            }
            if (const auto stream = strong->media_stream()) {
                return stream->remove_incoming_video(endpoint);
            }
            {
                const std::lock_guard lock(strong->mutex_);
                if (!strong->pending_content_.contains(endpoint)) {
                    return false;
                }
                auto const removed_channel = strong->incoming_video_channels_.extract(endpoint);
                strong->pending_content_.erase(endpoint);
            }
            return true;
        });
    }

    void GroupConnection::on_request_participants(const std::function<void(models::ParticipantsRequest)>& callback) {
        request_participants_callback_ = callback;
    }

    void GroupConnection::set_e2e_encryptor(media::E2EEncryptor* encryptor) {
        this->encryptor_ = encryptor;
    }

    void GroupConnection::add_incoming_audio(const int64_t user_id, const uint32_t ssrc, const std::string& endpoint) {
        models::MediaContent audio_content;
        audio_content.type = models::MediaContent::Type::Audio;
        audio_content.ssrc = ssrc;
        audio_content.user_id = user_id;
        audio_content.rtp_extensions = media_config_.audio_rtp_extensions;
        audio_content.payload_types = media_config_.audio_payload_types;
        add_incoming_smart_source(endpoint, audio_content);
    }

    void GroupConnection::enable_audio_incoming(const bool enable) {
        if (const auto stream = media_stream()) {
            stream->enable_audio_incoming(enable);
        } else {
            NativeNetworkInterface::enable_audio_incoming(enable);
        }
    }

    void GroupConnection::enable_video_incoming(const bool enable, const bool is_screen_cast) {
        if (const auto stream = media_stream()) {
            stream->enable_video_incoming(enable, is_screen_cast);
        } else {
            NativeNetworkInterface::enable_video_incoming(enable, is_screen_cast);
        }
    }

    void GroupConnection::begin_audio_channel_cleanup_timer() {
        if (closed_) {
            return;
        }
        const std::weak_ptr weak(shared_from_this());
        network_thread().PostDelayedTask(
            [weak] {
                const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
                if (!strong) {
                    return;
                }
                std::vector<std::string> remove_channels;
                {
                    const std::lock_guard lock(strong->mutex_);
                    const auto timestamp = webrtc::TimeMillis();
                    for (const auto& [channel_id, channel] : strong->incoming_audio_channels_) {
                        if (channel->get_activity() < timestamp - 1000) {
                            remove_channels.push_back(channel_id);
                        }
                    }
                }
                for (const auto& channel_id : remove_channels) {
                    strong->remove_incoming_audio(channel_id);
                }
                strong->begin_audio_channel_cleanup_timer();
            },
            webrtc::TimeDelta::Millis(500)
        );
    }

    bool GroupConnection::is_group_connection() const {
        return true;
    }

    void GroupConnection::close() {
        outgoing_video_ssrc_groups_.clear();
        close_media_stream();
        NativeNetworkInterface::close();
    }

    std::shared_ptr<mtproto::MTProtoStream> GroupConnection::media_stream() const {
        const std::lock_guard lock(stream_mutex_);
        return mtproto_stream_;
    }

    void GroupConnection::close_media_stream() {
        std::shared_ptr<mtproto::MTProtoStream> stream;
        {
            const std::lock_guard lock(stream_mutex_);
            stream = std::move(mtproto_stream_);
        }
        if (stream) {
            stream->close();
        }
    }

    ResponsePayload::Media GroupConnection::get_media_config() const {
        return media_config_;
    }

    ConnectionMode GroupConnection::get_connection_mode() const {
        return connection_mode_;
    }

    bool GroupConnection::supports_renomination() const {
        return false;
    }

    bool GroupConnection::get_custom_parameter_bool(const std::string& name) const {
        return false;
    }

    webrtc::IceRole GroupConnection::ice_role() const {
        return webrtc::ICEROLE_CONTROLLED;
    }

    webrtc::IceMode GroupConnection::ice_mode() const {
        return webrtc::ICEMODE_FULL;
    }

    std::optional<webrtc::SSLRole> GroupConnection::dtls_role() const {
        return webrtc::SSLRole::SSL_SERVER;
    }

    std::pair<webrtc::ServerAddresses, std::vector<webrtc::RelayServerConfig>> GroupConnection::get_stun_and_turn_servers() {
        return {{}, {}};
    }

    webrtc::RelayPortFactoryInterface* GroupConnection::get_relay_port_factory() {
        return nullptr;
    }

    void GroupConnection::register_transport_callbacks(webrtc::P2PTransportChannel* transport_channel) {
        const std::weak_ptr weak(shared_from_this());
        transport_channel->RegisterReceivedPacketCallback(this, [weak](webrtc::PacketTransportInternal*, const webrtc::ReceivedIpPacket&) {
            const auto strong = std::static_pointer_cast<GroupConnection>(weak.lock());
            if (!strong) {
                return;
            }
            strong->last_network_activity_ms_ = webrtc::TimeMillis();
        });
    }

    webrtc::TimeDelta GroupConnection::get_regather_on_failed_networks_interval() {
        return webrtc::TimeDelta::Seconds(2);
    }
} // wrtc::interfaces
