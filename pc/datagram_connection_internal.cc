/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "pc/datagram_connection_internal.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>

#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/candidate.h"
#include "api/crypto/crypto_options.h"
#include "api/datagram_connection.h"
#include "api/dtls_transport_interface.h"
#include "api/environment/environment.h"
#include "api/ice_transport_interface.h"
#include "api/make_ref_counted.h"
#include "api/scoped_refptr.h"
#include "api/sequence_checker.h"
#include "api/transport/ecn_marking.h"
#include "api/transport/enums.h"
#include "api/units/timestamp.h"
#include "call/rtp_demuxer.h"
#include "modules/congestion_controller/include/receive_side_congestion_controller.h"
#include "modules/congestion_controller/rtp/transport_feedback_adapter.h"
#include "modules/congestion_controller/rtp/transport_feedback_demuxer.h"
#include "modules/rtp_rtcp/include/rtp_rtcp_defines.h"
#include "modules/rtp_rtcp/source/rtcp_packet.h"
#include "modules/rtp_rtcp/source/rtp_packet.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "modules/rtp_rtcp/source/rtp_rtcp_impl2.h"
#include "p2p/base/p2p_constants.h"
#include "p2p/base/p2p_transport_channel.h"
#include "p2p/base/packet_transport_internal.h"
#include "p2p/base/transport_description.h"
#include "p2p/dtls/dtls_transport.h"
#include "p2p/dtls/dtls_transport_internal.h"
#include "pc/dtls_srtp_transport.h"
#include "pc/dtls_transport.h"
#include "pc/ice_transport.h"
#include "pc/loss_based_circuit_breaker.h"
#include "rtc_base/async_packet_socket.h"
#include "rtc_base/checks.h"
#include "rtc_base/copy_on_write_buffer.h"
#include "rtc_base/crypto_random.h"
#include "rtc_base/logging.h"
#include "rtc_base/network/received_packet.h"
#include "rtc_base/network/sent_packet.h"
#include "rtc_base/rtc_certificate.h"
#include "rtc_base/ssl_stream_adapter.h"
#include "video/call_stats2.h"

namespace webrtc {
namespace {
using PacketMetadata = DatagramConnection::Observer::PacketMetadata;

// Fixed SSRC for DatagramConnections. Transport won't be shared with any
// other streams, so a single fixed SSRC is safe.
constexpr uint32_t kDatagramConnectionSsrc = 0;
constexpr uint8_t kProtocolRtpPayloadType = 0;

const size_t kMaxRtpPacketLen = 2048;
const size_t kIceUfragLength = 16;
<<<<<<< HEAD
const size_t kMinPayloadLengthForRtpCheck = 2;
=======
const int kMinSendSidePacketHistorySize = 600;
constexpr size_t kRtpHeaderLen = 12;
>>>>>>> de072aa8569ca (Add circuit breaker in RtcTransport)

// Helper function to create IceTransportInit
IceTransportInit CreateIceTransportInit(const Environment& env,
                                        PortAllocator* allocator) {
  IceTransportInit init(env);
  init.set_port_allocator(allocator);
  return init;
}

// Helper function to create DtlsTransportInternal
std::unique_ptr<DtlsTransportInternal> CreateDtlsTransportInternal(
    const Environment& env,
    IceTransportInternal* transport_channel) {
  return std::make_unique<DtlsTransportInternalImpl>(
      env, make_ref_counted<IceTransportWithPointer>(transport_channel),
      CryptoOptions{},
      /*ssl_max_version=*/SSL_PROTOCOL_DTLS_13);
}

bool IsRtpOrRtcpPacket(uint8_t first_byte) {
  return (first_byte & 0xc0) == 0x80;
}

uint8_t ParsePayloadType(uint8_t second_byte) {
  return second_byte & 0x7F;
}

bool PayloadTypeIsReservedForRtcp(uint8_t payload_type) {
  return 64 <= payload_type && payload_type < 96;
}

}  // namespace

class DatagramConnectionInternal::RtpRtcpController
    : public RtcpLossNotificationObserver,
      public NetworkLinkRtcpObserver,
      public BitrateStatisticsObserver,
      public Transport {
 public:
  RtpRtcpController(const Environment& env,
                    DtlsSrtpTransport* dtls_srtp_transport,
                    DatagramCircuitBreaker* circuit_breaker)
      : env_(env),
        dtls_srtp_transport_(dtls_srtp_transport),
        circuit_breaker_(circuit_breaker) {
    RtpRtcpInterface::Configuration send_rtp_rtcp_configuration;
    send_rtp_rtcp_configuration.audio = false;
    send_rtp_rtcp_configuration.receiver_only = false;
    send_rtp_rtcp_configuration.outgoing_transport = this;
    send_rtp_rtcp_configuration.rtcp_loss_notification_observer = this;
    send_rtp_rtcp_configuration.network_link_rtcp_observer = this;
    send_rtp_rtcp_configuration.send_bitrate_observer = this;
    send_rtp_rtcp_configuration.require_frame_encryption = true;
    send_rtp_rtcp_configuration.rtcp_report_interval_ms = 1000;
    send_rtp_rtcp_configuration.local_media_ssrc = kDatagramConnectionSsrc;

    send_rtp_rtcp_ =
        ModuleRtpRtcpImpl2::CreateSendModule(env, send_rtp_rtcp_configuration);
    send_rtp_rtcp_->SetSendingStatus(true);
    send_rtp_rtcp_->SetSendingMediaStatus(true);
    send_rtp_rtcp_->SetRTCPStatus(RtcpMode::kCompound);

    // Set NACK.
    send_rtp_rtcp_->SetStorePacketsStatus(true, kMinSendSidePacketHistorySize);

    RtpRtcpInterface::Configuration receive_rtp_rtcp_configuration;
    receive_rtp_rtcp_configuration.audio = false;
    receive_rtp_rtcp_configuration.receiver_only = true;
    receive_rtp_rtcp_configuration.outgoing_transport = this;
    receive_rtp_rtcp_configuration.local_media_ssrc = kDatagramConnectionSsrc;

    receive_rtp_rtcp_ = ModuleRtpRtcpImpl2::CreateReceiveModule(
        env, receive_rtp_rtcp_configuration,
        [] { return kDatagramConnectionSsrc; });
    receive_rtp_rtcp_->SetRTCPStatus(RtcpMode::kCompound);

    receive_side_cc_ = std::make_unique<ReceiveSideCongestionController>(
        env, std::bind_front(&RtpRtcpController::SendCombinedRtcpPacket, this),
        std::bind_front(&RtpRtcpController::SendRemb, this));
    receive_side_cc_->SetPreferredRtcpCcAckType(RtcpFeedbackType::CCFB);

    call_stats_ = std::make_unique<internal::CallStats>(
        &env_.clock(), TaskQueueBase::Current());
  }

  ~RtpRtcpController() override {}
  RtpRtcpController(const RtpRtcpController&) = delete;
  RtpRtcpController& operator=(const RtpRtcpController&) = delete;

  // RtcpLossNotificationObserver
  void OnReceivedLossNotification(uint32_t ssrc,
                                  uint16_t seq_num_of_last_decodable,
                                  uint16_t seq_num_of_last_received,
                                  bool decodability_flag) override {
    // Handle the loss notification.
    RTC_LOG(LS_INFO)
        << "RtcpLossNotificationObserver::OnReceivedLossNotification - ssrc: "
        << ssrc << ", seq_num_of_last_decodable: " << seq_num_of_last_decodable
        << ", seq_num_of_last_received: " << seq_num_of_last_received
        << ", decodability_flag: " << decodability_flag;
  }

  // NetworkLinkRtcpObserver
  void OnTransportFeedback(Timestamp receive_time,
                           const rtcp::TransportFeedback& feedback) override {
    // Handle transport feedback.
    RTC_LOG(LS_INFO)
        << "NetworkLinkRtcpObserver::OnTransportFeedback - receive_time: "
        << receive_time
        << ", feedback.BlockLength(): " << feedback.BlockLength();
  }

  void OnCongestionControlFeedback(
      Timestamp receive_time,
      const rtcp::CongestionControlFeedback& feedback) override {
    RTC_LOG(LS_INFO) << "NetworkLinkRtcpObserver::OnCongestionControlFeedback "
                        "- receive_time: "
                     << receive_time
                     << ", feedback.BlockLength(): " << feedback.BlockLength();
    auto feedback_msg =
        transport_feedback_adapter_.ProcessCongestionControlFeedback(
            feedback, receive_time);
    if (feedback_msg) {
      feedback_demuxer_.OnTransportFeedback(*feedback_msg);
      if (circuit_breaker_) {
        circuit_breaker_->OnTransportFeedback(*feedback_msg);
      }
    }
  }

  void OnReport(Timestamp receive_time,
                ArrayView<const ReportBlockData> report_blocks) override {
    RTC_LOG(LS_INFO) << "NetworkLinkRtcpObserver::OnReport - receive_time: "
                     << receive_time
                     << ", report_blocks.size(): " << report_blocks.size();
  }

  void OnRttUpdate(Timestamp receive_time, TimeDelta rtt) override {
    RTC_LOG(LS_INFO) << "NetworkLinkRtcpObserver::OnRttUpdate - receive_time: "
                     << receive_time << ", rtt: " << rtt.ms();
    RoundTripTimeUpdate report;
    report.receive_time = receive_time;
    report.round_trip_time = rtt.RoundTo(TimeDelta::Millis(1));
    report.smoothed = false;
  }

  // BitrateStatisticsObserver
  void Notify(uint32_t total_bitrate_bps,
              uint32_t retransmit_bitrate_bps,
              uint32_t ssrc) override {
    RTC_LOG(LS_INFO)
        << "BitrateStatisticsObserver::Notify - total_bitrate_bps: "
        << total_bitrate_bps
        << ", retransmit_bitrate_bps: " << retransmit_bitrate_bps
        << ", ssrc: " << ssrc;
  }

  // Transport
  bool SendRtp(ArrayView<const uint8_t> packet,
               const PacketOptions& options) override {
    RTC_LOG(LS_INFO) << "Transport::SendRtp - packet.size(): " << packet.size();

    // Copy the payload into a buffer with some extra capacity to allow space
    // for the SRTP encryption tag to be added.
    CopyOnWriteBuffer buffer(reinterpret_cast<const uint8_t*>(packet.data()),
                             packet.size(), kMaxRtpPacketLen);
    // Provide the flag PF_SRTP_BYPASS as these packets are being encrypted by
    // SRTP, so should bypass DTLS encryption.
    dtls_srtp_transport_->SendRtpPacket(&buffer, AsyncSocketPacketOptions(),
                                        /*flags=*/PF_SRTP_BYPASS);

    return true;
  }

  bool SendRtcp(ArrayView<const uint8_t> packet,
                const PacketOptions& options) override {
    RTC_LOG(LS_INFO) << "Transport::SendRtcp - packet.size(): "
                     << packet.size();

    CopyOnWriteBuffer buffer(reinterpret_cast<const uint8_t*>(packet.data()),
                             packet.size(), kMaxRtpPacketLen);
    // Provide the flag PF_SRTP_BYPASS as these packets are being encrypted by
    // SRTP, so should bypass DTLS encryption.
    dtls_srtp_transport_->SendRtcpPacket(&buffer, AsyncSocketPacketOptions(),
                                         /*flags=*/PF_SRTP_BYPASS);

    return true;
  }

  bool SendPacket(ArrayView<const uint8_t> packet) {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    // TODO(crbug.com/443019066): Update this representation inside an SRTP
    // packet as the spec level discussions continue.
    std::unique_ptr<RtpPacketToSend> packet_to_send =
        std::make_unique<RtpPacketToSend>(/*extensions=*/nullptr);
    packet_to_send->SetSequenceNumber(next_seq_num_++);
    packet_to_send->SetTimestamp(next_ts_++);
    packet_to_send->SetPayloadType(kProtocolRtpPayloadType);
    packet_to_send->SetSsrc(kDatagramConnectionSsrc);
    packet_to_send->SetMarker(true);
    packet_to_send->SetPayload(packet);
    packet_to_send->SetPayloadSize(packet.size());
    packet_to_send->set_transport_sequence_number(next_transport_seq_num_);
    packet_to_send->set_packet_type(RtpPacketMediaType::kVideo);

    Timestamp send_time = env_.clock().CurrentTime();
    transport_feedback_adapter_.AddPacket(*packet_to_send, PacedPacketInfo(),
                                          0u,  // Per packet overhead bytes.,
                                          send_time);

    if (!send_rtp_rtcp_->CanSendPacket(*packet_to_send))
      return false;

    send_rtp_rtcp_->SendPacket(std::move(packet_to_send), PacedPacketInfo());

    SentPacketInfo sent_packet;
    sent_packet.send_time_ms = send_time.ms();
    sent_packet.info.included_in_allocation = true;
    sent_packet.info.packet_size_bytes = packet.size();
    sent_packet.packet_id =
        next_transport_seq_num_++;  // Transport sequence number
    sent_packet.info.included_in_feedback = true;
    auto sent_msg = transport_feedback_adapter_.ProcessSentPacket(sent_packet);

    return true;
  }

  void OnRtpPacket(const RtpPacketReceived& packet) {
    RTC_LOG(LS_INFO) << "OnRtpPacket: " << packet.size();

    receive_side_cc_->OnReceivedPacket(packet, MediaType::VIDEO);
    receive_side_cc_->MaybeProcess();
  }

  void OnRtcpPacket(CopyOnWriteBuffer* packet, int64_t packet_time_us) {
    RTC_LOG(LS_INFO) << "OnRtcpPacket: " << packet->size();

    ArrayView<const uint8_t> packet_view(packet->cdata(), packet->size());
    send_rtp_rtcp_->IncomingRtcpPacket(packet_view);
    receive_rtp_rtcp_->IncomingRtcpPacket(packet_view);
  }

 private:
  void SendCombinedRtcpPacket(
      std::vector<std::unique_ptr<rtcp::RtcpPacket>> packets);

  void SendRemb(int64_t bitrate_bps, std::vector<uint32_t> ssrcs);

  std::unique_ptr<ModuleRtpRtcpImpl2> send_rtp_rtcp_;
  std::unique_ptr<ModuleRtpRtcpImpl2> receive_rtp_rtcp_;

  const Environment env_;

  DtlsSrtpTransport* dtls_srtp_transport_;
  DatagramCircuitBreaker* circuit_breaker_;

  const SequenceChecker sequence_checker_;
  uint16_t next_seq_num_ RTC_GUARDED_BY(sequence_checker_) = 0;
  uint32_t next_ts_ RTC_GUARDED_BY(sequence_checker_) = 10000;
  uint16_t next_transport_seq_num_ RTC_GUARDED_BY(sequence_checker_) = 0;
  std::unique_ptr<ReceiveSideCongestionController> receive_side_cc_;

  TransportFeedbackDemuxer feedback_demuxer_;
  TransportFeedbackAdapter transport_feedback_adapter_;

  std::unique_ptr<internal::CallStats> call_stats_;
};

void DatagramConnectionInternal::RtpRtcpController::SendCombinedRtcpPacket(
    std::vector<std::unique_ptr<rtcp::RtcpPacket>> packets) {
  // ReceiveSideCongestionController prepares combined RTCP packets.
  RTC_LOG(LS_INFO) << "SendCombinedRtcpPacket: " << packets.size();

  send_rtp_rtcp_->SendCombinedRtcpPacket(std::move(packets));
}

void DatagramConnectionInternal::RtpRtcpController::SendRemb(
    int64_t bitrate_bps,
    std::vector<uint32_t> ssrcs) {}

DatagramConnectionInternal::DatagramConnectionInternal(
    const Environment& env,
    std::unique_ptr<PortAllocator> port_allocator,
    absl::string_view transport_name,
    bool ice_controlling,
    scoped_refptr<RTCCertificate> certificate,
    std::unique_ptr<Observer> observer,
    WireProtocol wire_protocol,
    std::unique_ptr<IceTransportInternal> custom_ice_transport_internal)
    : env_(env),
      wire_protocol_(wire_protocol),
      observer_(std::move(observer)),
      port_allocator_(std::move(port_allocator)),
      transport_channel_(
          custom_ice_transport_internal
              ? std::move(custom_ice_transport_internal)
              : P2PTransportChannel::Create(
                    transport_name,
                    ICE_CANDIDATE_COMPONENT_RTP,
                    CreateIceTransportInit(env, port_allocator_.get()))),
      internal_transport_(
          CreateDtlsTransportInternal(env, transport_channel_.get())),
      dtls_transport_(
          make_ref_counted<DtlsTransport>(internal_transport_.get())),
      dtls_srtp_transport_(
          wire_protocol_ == WireProtocol::kDtlsSrtp
              ? std::make_unique<DtlsSrtpTransport>(/*rtcp_mux_enabled=*/true,
                                                    env.field_trials())
              : nullptr),
      ice_username_fragment_(CreateRandomString(kIceUfragLength)),
      ice_password_(CreateRandomString(ICE_PWD_LENGTH)) {
  RTC_CHECK(observer_);

  internal_transport_->RegisterReceivedPacketCallback(
      this, [this](PacketTransportInternal* transport,
                   const ReceivedIpPacket& packet) {
        if (packet.decryption_info() != ReceivedIpPacket::kDtlsDecrypted) {
          // Ignore eg SRTP encrypted packets which are handled within
          // dtls_srtp_transport_.
          return;
        }
        this->OnDtlsPacket(
            CopyOnWriteBuffer(packet.payload().data(), packet.payload().size()),
            packet.arrival_time().value_or(Timestamp::MinusInfinity()));
      });
  if (wire_protocol_ == WireProtocol::kDtlsSrtp) {
    dtls_srtp_transport_->SetDtlsTransports(internal_transport_.get(),
                                            /*rtcp_dtls_transport=*/nullptr);
  }

  internal_transport_->ice_transport()->SubscribeCandidateGathered(
      this,
      std::bind_front(&DatagramConnectionInternal::OnCandidateGathered, this));

  if (wire_protocol_ == WireProtocol::kDtls) {
    internal_transport_->SubscribeWritableState(this, [this](bool is_writable) {
      this->OnWritableStatePossiblyChanged();
    });
  } else {
    dtls_srtp_transport_->SubscribeWritableState(
        this, [this](bool) { this->OnWritableStatePossiblyChanged(); });
  }

  transport_channel_->SubscribeIceTransportStateChanged(
      this, [this](IceTransportInternal* transport) {
        if (transport->GetIceTransportState() ==
            webrtc::IceTransportState::kFailed) {
          OnConnectionError();
        }
      });
  internal_transport_->SubscribeDtlsHandshakeError(
      this, [this](webrtc::SSLHandshakeError) { OnConnectionError(); });

  internal_transport_->SubscribeDtlsTransportState(
      this, [this](DtlsTransportInternal* transport, DtlsTransportState state) {
        dtls_transport_->OnInternalDtlsState(transport);
      });

  // TODO(crbug.com/443019066): Bind to SetCandidateErrorCallback() and
  // propagate back to the Observer.
  internal_transport_->ice_transport()->SetIceParameters(
      IceParameters(ice_username_fragment_, ice_password_,
                    /*ice_renomination=*/false));
  internal_transport_->ice_transport()->SetIceRole(
      ice_controlling ? ICEROLE_CONTROLLING : ICEROLE_CONTROLLED);
  internal_transport_->ice_transport()->MaybeStartGathering();

  if (wire_protocol_ == WireProtocol::kDtlsSrtp) {
    // Match everything for our fixed SSRC (should be everything).
    RtpDemuxerCriteria demuxer_criteria = RtpDemuxerCriteria::MatchAny();
    dtls_srtp_transport_->RegisterRtpDemuxerSink(demuxer_criteria, this);

    dtls_srtp_transport_->SubscribeSentPacket(
        this, [this](const SentPacketInfo& packet) { OnSentPacket(packet); });

    dtls_srtp_transport_->SubscribeRtcpPacketReceived(
        this, [this](CopyOnWriteBuffer buffer,
                     std::optional<Timestamp> packet_time_ms, EcnMarking) {
          PacketMetadata metadata{.receive_time = packet_time_ms.value_or(
                                      Timestamp::MinusInfinity())};
          observer_->OnPacketReceived(buffer, metadata);
          rtp_rtcp_controller_->OnRtcpPacket(&buffer,
                                             metadata.receive_time.ms());
        });

    circuit_breaker_ = std::make_unique<LossBasedCircuitBreaker>(
        &env_.field_trials(), LossBasedCircuitBreaker::Config{});
    rtp_rtcp_controller_ = new RtpRtcpController(
        env_, dtls_srtp_transport_.get(), circuit_breaker_.get());
  } else {
    internal_transport_->ice_transport()->SubscribeSentPacket(
        this, [this](PacketTransportInternal*, const SentPacketInfo& packet) {
          OnSentPacket(packet);
        });
  }

  RTC_CHECK(internal_transport_->SetLocalCertificate(certificate));
}

DatagramConnectionInternal::~DatagramConnectionInternal() {
  dtls_transport_->Clear(internal_transport_.get());
}

void DatagramConnectionInternal::SetRemoteIceParameters(
    const IceParameters& ice_parameters) {
  if (current_state_ != State::kActive) {
    // TODO(crbug.com/443019066): Propagate an error back to the caller.
    return;
  }

  internal_transport_->ice_transport()->SetRemoteIceParameters(ice_parameters);
}

void DatagramConnectionInternal::AddRemoteCandidate(
    const Candidate& candidate) {
  if (current_state_ != State::kActive) {
    // TODO(crbug.com/443019066): Propagate an error back to the caller.
    return;
  }

  internal_transport_->ice_transport()->AddRemoteCandidate(candidate);
}

bool DatagramConnectionInternal::Writable() {
  if (current_state_ != State::kActive) {
    return false;
  }
  if (wire_protocol_ == WireProtocol::kDtls) {
    return internal_transport_->writable();
  }
  return internal_transport_->ice_transport()->writable() &&
         dtls_srtp_transport_->IsSrtpActive();
}

void DatagramConnectionInternal::SetRemoteDtlsParameters(
    absl::string_view digestAlgorithm,
    const uint8_t* digest,
    size_t digest_len,
    SSLRole ssl_role) {
  if (current_state_ != State::kActive) {
    // TODO(crbug.com/443019066): Propagate an error back to the caller.
    return;
  }

  webrtc::SSLRole mapped_ssl_role =
      ssl_role == SSLRole::kClient ? SSL_CLIENT : SSL_SERVER;
  internal_transport_->SetRemoteParameters(digestAlgorithm, digest, digest_len,
                                           mapped_ssl_role);
}

void DatagramConnectionInternal::SendPackets(
    std::span<PacketSendParameters> packets) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  for (size_t i = 0; i < packets.size(); ++i) {
    SendSinglePacket(packets[i],
                     /*last_packet_in_batch=*/i == packets.size() - 1);
  }
}

void DatagramConnectionInternal::SendSinglePacket(
    const PacketSendParameters& packet,
    bool last_packet_in_batch) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);

  if (current_state_ != State::kActive) {
    DispatchSendOutcome(packet.id, Observer::SendOutcome::Status::kNotSent);
    return;
  }

  if (circuit_breaker_ &&
      !circuit_breaker_->AllowSend(packet.payload.size(),
                                   env_.clock().CurrentTime())) {
    DispatchSendOutcome(packet.id, Observer::SendOutcome::Status::kNotSent);
    return;
  }

  AsyncSocketPacketOptions options;
  options.packet_id = packet.id;
  options.batchable = true;
  options.last_packet_in_batch = last_packet_in_batch;

  if (wire_protocol_ == WireProtocol::kDtls) {
    // Directly send the payload inside a DTLS packet.
    internal_transport_->SendPacket(
        reinterpret_cast<const char*>(packet.payload.data()),
        packet.payload.size(), options);
    return;
  }

  if (!dtls_srtp_transport_->IsSrtpActive()) {
    RTC_LOG(LS_ERROR) << "Dropping packet on non-active SRTP connection";
    DispatchSendOutcome(packet.id, Observer::SendOutcome::Status::kNotSent);
    return;
  }

  if (packet.payload.size() >= kMinPayloadLengthForRtpCheck &&
      IsRtpOrRtcpPacket(packet.payload[0])) {
    // Copy the payload into a buffer with some extra capacity to allow space
    // for the SRTP encryption tag to be added.
    CopyOnWriteBuffer buffer(packet.payload.data(), packet.payload.size(),
                             kMaxRtpPacketLen);

    // Provide the flag PF_SRTP_BYPASS as these packets are being encrypted by
    // SRTP, so should bypass DTLS encryption.
    uint8_t send_flags = PF_SRTP_BYPASS;
    bool send_successful;
    if (PayloadTypeIsReservedForRtcp(ParsePayloadType(packet.payload[1]))) {
      send_successful =
          dtls_srtp_transport_->SendRtcpPacket(&buffer, options, send_flags);
    } else {
      send_successful =
          dtls_srtp_transport_->SendRtpPacket(&buffer, options, send_flags);
    }

    if (!send_successful) {
      DispatchSendOutcome(packet.id, Observer::SendOutcome::Status::kNotSent);
    }
  } else {
    ArrayView<const uint8_t> packet_view(packet.payload.data(),
                                         packet.payload.size());

    bool send_successful = rtp_rtcp_controller_->SendPacket(packet_view);

    if (!send_successful) {
      DispatchSendOutcome(packet.id, Observer::SendOutcome::Status::kNotSent);
    }
  }
}

void DatagramConnectionInternal::Terminate(
    absl::AnyInvocable<void()> terminate_complete_callback) {
  if (current_state_ != State::kActive) {
    terminate_complete_callback();
    return;
  }

  if (wire_protocol_ == WireProtocol::kDtlsSrtp) {
    dtls_srtp_transport_->UnregisterRtpDemuxerSink(this);
  }
  // TODO(crbug.com/443019066): Once we need asynchronous termination, set state
  // to TerminationInProgress here and Terminated later once done.
  current_state_ = State::kTerminated;
  terminate_complete_callback();
}
void DatagramConnectionInternal::OnCandidateGathered(
    IceTransportInternal*,
    const Candidate& candidate) {
  if (current_state_ != State::kActive) {
    return;
  }
  observer_->OnCandidateGathered(candidate);
}

void DatagramConnectionInternal::OnTransportWritableStateChanged(
    PacketTransportInternal*) {
  OnWritableStatePossiblyChanged();
}

void DatagramConnectionInternal::OnWritableStatePossiblyChanged() {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  if (current_state_ != State::kActive) {
    return;
  }
  bool writable = Writable();
  if (last_writable_state_ != writable) {
    observer_->OnWritableChange();
    last_writable_state_ = writable;
  }
}

void DatagramConnectionInternal::OnConnectionError() {
  if (current_state_ != State::kActive) {
    return;
  }
  observer_->OnConnectionError();
}

void DatagramConnectionInternal::OnRtpPacket(const RtpPacketReceived& packet) {
  if (current_state_ != State::kActive) {
    return;
  }
  PacketMetadata metadata{.receive_time = packet.arrival_time()};
  if (packet.PayloadType() == kProtocolRtpPayloadType) {
    observer_->OnPacketReceived(
        packet.Buffer().Slice(kRtpHeaderLen,
                              packet.Buffer().size() - kRtpHeaderLen),
        metadata);
  } else {
    observer_->OnPacketReceived(packet.Buffer(), metadata);
  }
  rtp_rtcp_controller_->OnRtpPacket(packet);
}

void DatagramConnectionInternal::OnDtlsPacket(CopyOnWriteBuffer packet,
                                              Timestamp receive_time) {
  if (current_state_ != State::kActive) {
    return;
  }
  PacketMetadata metadata{.receive_time = receive_time};
  observer_->OnPacketReceived(packet, metadata);
}

void DatagramConnectionInternal::OnSentPacket(const SentPacketInfo& sent_info) {
  Observer::SendOutcome outcome{};
  outcome.id = sent_info.packet_id;
  outcome.status = Observer::SendOutcome::Status::kSuccess;
  outcome.send_time = Timestamp::Millis(sent_info.send_time_ms);
  outcome.bytes_sent = sent_info.info.packet_size_bytes;
  observer_->OnSendOutcome(outcome);
}

void DatagramConnectionInternal::DispatchSendOutcome(
    PacketId id,
    Observer::SendOutcome::Status status) {
  Observer::SendOutcome outcome{};
  outcome.id = id;
  outcome.status = status;
  observer_->OnSendOutcome(outcome);
}

}  // namespace webrtc
