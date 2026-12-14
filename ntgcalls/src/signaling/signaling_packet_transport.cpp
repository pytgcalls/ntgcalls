//
// Created by Lauren on 14/03/24.
//

#include <ntgcalls/signaling/signaling_packet_transport.hpp>

namespace ntgcalls::signaling {
    SignalingPacketTransport::~SignalingPacketTransport() {
        emit_data_ = nullptr;
    }

    void SignalingPacketTransport::receive_data(const bytes::binary& data) {
        NotifyPacketReceived(
            webrtc::ReceivedIpPacket(
                std::span(data.data(), data.size()),
                webrtc::SocketAddress(),
                std::nullopt,
                webrtc::EcnMarking::kNotEct,
                webrtc::ReceivedIpPacket::kDtlsDecrypted
            )
        );
    }

    void SignalingPacketTransport::set_writable(const bool writable) {
        if (writable_ != writable) {
            writable_ = writable;
            NotifyWritableState(this);
        }
    }

    const std::string& SignalingPacketTransport::transport_name() const {
        return transport_name_;
    }

    bool SignalingPacketTransport::writable() const {
        return writable_;
    }

    bool SignalingPacketTransport::receiving() const {
        return false;
    }

    int SignalingPacketTransport::SendPacket(const char* data, const size_t len, const webrtc::AsyncSocketPacketOptions& options, int) {
        emit_data_(bytes::binary(data, data + len));
        webrtc::SentPacketInfo sent_packet;
        sent_packet.packet_id = options.packet_id;
        NotifySentPacket(this, sent_packet);
        return static_cast<int>(len);
    }

    int SignalingPacketTransport::SetOption(webrtc::Socket::Option, int) {
        return 0;
    }

    bool SignalingPacketTransport::GetOption(webrtc::Socket::Option, int*) {
        return false;
    }

    int SignalingPacketTransport::GetError() {
        return 0;
    }

    std::optional<webrtc::NetworkRoute> SignalingPacketTransport::network_route() const {
        return std::nullopt;
    }

    webrtc::DtlsTransportState SignalingPacketTransport::dtls_state() const {
        return webrtc::DtlsTransportState::kNew;
    }

    int SignalingPacketTransport::component() const {
        return 0;
    }

    bool SignalingPacketTransport::IsDtlsActive() const {
        return false;
    }

    bool SignalingPacketTransport::GetDtlsRole(webrtc::SSLRole*) const {
        return false;
    }

    bool SignalingPacketTransport::SetDtlsRole(webrtc::SSLRole) {
        return false;
    }

    bool SignalingPacketTransport::GetSslVersionBytes(int*) const {
        return false;
    }

    bool SignalingPacketTransport::GetSrtpCryptoSuite(int*) const {
        return false;
    }

    bool SignalingPacketTransport::GetSslCipherSuite(int*) const {
        return false;
    }

    std::optional<absl::string_view> SignalingPacketTransport::GetTlsCipherSuiteName() const {
        return std::nullopt;
    }

    uint16_t SignalingPacketTransport::GetSslPeerSignatureAlgorithm() const {
        return 0;
    }

    bool SignalingPacketTransport::SetLocalCertificate(const webrtc::scoped_refptr<webrtc::RTCCertificate>&) {
        return false;
    }

    std::unique_ptr<webrtc::SSLCertChain> SignalingPacketTransport::GetRemoteSSLCertChain() const {
        return nullptr;
    }

    webrtc::RTCError SignalingPacketTransport::SetRemoteParameters(absl::string_view, const uint8_t*, size_t, std::optional<webrtc::SSLRole>) {
        return webrtc::RTCError::OK();
    }

    webrtc::IceTransportInternal* SignalingPacketTransport::ice_transport() {
        return nullptr;
    }

    uint16_t SignalingPacketTransport::GetSslGroupId() const {
        return 0;
    }

    bool SignalingPacketTransport::AppendSrtpKeyingMaterial(webrtc::ZeroOnFreeBuffer<unsigned char>&) {
        return false;
    }

    void SignalingPacketTransport::MaybeStartDtlsInStun() {}
} // ntgcalls::signaling
