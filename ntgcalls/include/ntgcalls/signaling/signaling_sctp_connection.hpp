//
// Created by Lauren on 16/03/24.
//

#pragma once
#include <media/sctp/sctp_transport_internal.h>
#include <net/dcsctp/public/dcsctp_socket_factory.h>
#include <ntgcalls/signaling/sctp_timers.hpp>
#include <ntgcalls/signaling/signaling_interface.hpp>
#include <ntgcalls/signaling/signaling_packet_transport.hpp>
#include <wrtc/utils/safe_thread.hpp>

namespace ntgcalls::signaling {

    class SignalingSctpConnection final: public SignalingInterface, public webrtc::DataChannelSink {
        class SocketFactory final: public dcsctp::DcSctpSocketFactory {
            SctpTimers timers_;

        public:
            explicit SocketFactory(const SctpTimers& timers);

            std::unique_ptr<dcsctp::DcSctpSocketInterface> Create(absl::string_view log_prefix, dcsctp::DcSctpSocketCallbacks& callbacks, std::unique_ptr<dcsctp::PacketObserver> packet_observer, const dcsctp::DcSctpOptions& options) override;
        };

        std::unique_ptr<SignalingPacketTransport> packet_transport_;
        std::unique_ptr<webrtc::SctpTransportInternal> sctp_transport_;
        std::vector<bytes::binary> pending_data_;
        bool allow_compression_ = false;
        bool is_ready_to_send_ = false;

    protected:
        [[nodiscard]] bool supports_compression() const override;

    public:
        SignalingSctpConnection(
            wrtc::utils::SafeThread& network_thread,
            wrtc::utils::SafeThread& signaling_thread,
            const webrtc::Environment& env,
            const crypto::EncryptionKey& key,
            const DataEmitter& on_emit_data,
            const DataReceiver& on_signal_data,
            bool allow_compression,
            const SctpTimers& timers
        );

        void close() override;

        void receive(const bytes::binary& data) override;

        void send(const bytes::binary& data) override;

        void OnReadyToSend() override;

        void OnDataReceived(int channel_id, webrtc::DataMessageType type, const webrtc::CopyOnWriteBuffer& buffer) override;

        void OnTransportClosed(webrtc::RTCError error) override;

        // Unused
        void OnChannelClosing(int channel_id) override {}
        void OnChannelClosed(int channel_id) override {}
        void OnBufferedAmountLow(int channel_id) override {}
        void OnTransportConnected() override {}
        void OnMaxMessageSize(int max_message_size) override {}
    };

} // ntgcalls::signaling
