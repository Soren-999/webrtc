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
#include <string>
#include <utility>

#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/array_view.h"
#include "api/candidate.h"
#include "api/crypto/crypto_options.h"
#include "api/datagram_connection.h"
#include "api/environment/environment.h"
#include "api/ice_transport_interface.h"
#include "api/make_ref_counted.h"
#include "api/scoped_refptr.h"
#include "api/sequence_checker.h"
#include "api/transport/enums.h"
#include "api/transport/goog_cc_factory.h"
#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/timestamp.h"
#include "call/rtp_demuxer.h"
#include "modules/congestion_controller/goog_cc/goog_cc_network_control.h"
#include "modules/congestion_controller/include/receive_side_congestion_controller.h"
#include "modules/congestion_controller/rtp/control_handler.h"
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
constexpr uint32_t kDatagramConnectionSsrc = 0x1EE7;

const int kMinSendSidePacketHistorySize = 600;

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
      env, transport_channel, CryptoOptions{},
      /*ssl_max_version=*/SSL_PROTOCOL_DTLS_13);
}
}  // namespace

class DatagramConnectionInternal::RtpRtcpController
    : public RtcpLossNotificationObserver,
      public NetworkLinkRtcpObserver,
      public BitrateStatisticsObserver,
      public Transport {
 public:
  RtpRtcpController(const Environment& env,
                    raw_ptr<DtlsSrtpTransport> dtls_srtp_transport)
      : env_(env),
        dtls_srtp_transport_(dtls_srtp_transport),
        network_controller_initial_config_(env) {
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
        std::make_unique<ModuleRtpRtcpImpl2>(env, send_rtp_rtcp_configuration);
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

    receive_rtp_rtcp_ = std::make_unique<ModuleRtpRtcpImpl2>(
        env, receive_rtp_rtcp_configuration);
    receive_rtp_rtcp_->SetRTCPStatus(RtcpMode::kCompound);

    network_controller_task_queue_ = env.task_queue_factory().CreateTaskQueue(
        "RtcTransport_network_controller", TaskQueueFactory::Priority::NORMAL);

    call_stats_ = std::make_unique<internal::CallStats>(
        &env_.clock(), TaskQueueBase::Current());

    cc_handler_ = std::make_unique<CongestionControlHandler>();

    int min_bitrate_bps = 0;
    int max_bitrate_bps = 1000000;
    int start_bitrate_bps = 500000;
    TargetRateConstraints constraints;
    constraints.at_time = env.clock().CurrentTime();
    constraints.min_data_rate = min_bitrate_bps >= 0
                                    ? DataRate::BitsPerSec(min_bitrate_bps)
                                    : DataRate::Zero();
    constraints.max_data_rate = max_bitrate_bps > 0
                                    ? DataRate::BitsPerSec(max_bitrate_bps)
                                    : DataRate::Infinity();
    if (start_bitrate_bps > 0) {
      constraints.starting_rate = DataRate::BitsPerSec(start_bitrate_bps);
    }

    StreamsConfig streams_config;
    streams_config.requests_alr_probing = false;
    streams_config.enable_repeated_initial_probing = false;

    network_controller_initial_config_.constraints = constraints;
    network_controller_initial_config_.stream_based_config = streams_config;

    GoogCcNetworkControllerFactory network_controller_factory;
    network_controller_ =
        network_controller_factory.Create(network_controller_initial_config_);

    network_controller_process_interval_ =
        network_controller_factory.GetProcessInterval();

    receive_side_cc_ = std::make_unique<ReceiveSideCongestionController>(
        env, std::bind_front(&RtpRtcpController::SendCombinedRtcpPacket, this),
        std::bind_front(&RtpRtcpController::SendRemb, this));
    // Use RFC8888 feedback for congestion control.
    receive_side_cc_->SetPreferredRtcpCcAckType(RtcpFeedbackType::CCFB);

    call_stats_->RegisterStatsObserver(receive_side_cc_.get());

    StartNetworkControllerTask();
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
    // Handle congestion control feedback (RFC 8888).
    auto feedback_msg =
        transport_feedback_adapter_.ProcessCongestionControlFeedback(
            feedback, receive_time);
    if (feedback_msg) {
      feedback_demuxer_.OnTransportFeedback(*feedback_msg);
      NetworkControlUpdate control_update =
          network_controller_->OnTransportPacketsFeedback(*feedback_msg);
    }
  }

  void OnReport(Timestamp receive_time,
                ArrayView<const ReportBlockData> report_blocks) override {
    RTC_LOG(LS_INFO) << "NetworkLinkRtcpObserver::OnReport - receive_time: "
                     << receive_time
                     << ", report_blocks.size(): " << report_blocks.size();
    TransportLossReport msg;
    msg.end_time = receive_time;
    NetworkControlUpdate control_update =
        network_controller_->OnTransportLossReport(msg);
  }

  void OnRttUpdate(Timestamp receive_time, TimeDelta rtt) override {
    RTC_LOG(LS_INFO) << "NetworkLinkRtcpObserver::OnRttUpdate - receive_time: "
                     << receive_time << ", rtt: " << rtt.ms();
    RoundTripTimeUpdate report;
    report.receive_time = receive_time;
    report.round_trip_time = rtt.RoundTo(TimeDelta::Millis(1));
    report.smoothed = false;
    if (network_controller_ && !report.round_trip_time.IsZero()) {
      NetworkControlUpdate control_update =
          network_controller_->OnRoundTripTimeUpdate(report);
    }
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

    NetworkControlUpdate update =
        static_cast<GoogCcNetworkController*>(network_controller_.get())
            ->GetNetworkState(env_.clock().CurrentTime());

    if (total_bitrate_bps > update.target_rate->target_rate.bps()) {
      RTC_LOG(LS_INFO)
          << "Current bitrate is higher than estimated target rate."
          << " current: " << total_bitrate_bps
          << ", target: " << update.target_rate->target_rate.bps();
    }
  }

  // Transport
  bool SendRtp(ArrayView<const uint8_t> packet,
               const PacketOptions& options) override {
    RTC_LOG(LS_INFO) << "Transport::SendRtp - packet.size(): " << packet.size();

    const size_t kMaxRtpPacketLen = 2048;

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

    const size_t kMaxRtpPacketLen = 2048;

    CopyOnWriteBuffer buffer(reinterpret_cast<const uint8_t*>(packet.data()),
                             packet.size(), kMaxRtpPacketLen);
    // Provide the flag PF_SRTP_BYPASS as these packets are being encrypted by
    // SRTP, so should bypass DTLS encryption.
    dtls_srtp_transport_->SendRtcpPacket(&buffer, AsyncSocketPacketOptions(),
                                         /*flags=*/PF_SRTP_BYPASS);

    return true;
  }

  void SendPacket(ArrayView<const uint8_t> packet) {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    // TODO(crbug.com/443019066): Update this representation inside an SRTP
    // packet as the spec level discussions continue.
    Timestamp send_time = env_.clock().CurrentTime();
    std::unique_ptr<RtpPacketToSend> packet_to_send =
        std::make_unique<RtpPacketToSend>(/*extensions=*/nullptr);
    packet_to_send->SetSequenceNumber(next_seq_num_++);
    packet_to_send->SetTimestamp(next_ts_++);
    packet_to_send->SetSsrc(kDatagramConnectionSsrc);
    packet_to_send->SetPayload(packet);
    packet_to_send->SetPayloadSize(packet.size());
    packet_to_send->set_transport_sequence_number(next_transport_seq_num_);
    packet_to_send->set_packet_type(RtpPacketMediaType::kVideo);

    transport_feedback_adapter_.AddPacket(*packet_to_send, PacedPacketInfo(),
                                          0u,  // Per packet overhead bytes.,
                                          send_time);

    if (send_rtp_rtcp_->CanSendPacket(*packet_to_send))
      send_rtp_rtcp_->SendPacket(std::move(packet_to_send), PacedPacketInfo());

    SentPacketInfo sent_packet;
    sent_packet.send_time_ms = send_time.ms();
    sent_packet.info.included_in_allocation = true;
    sent_packet.info.packet_size_bytes = packet.size();
    sent_packet.packet_id =
        next_transport_seq_num_++;  // Transport sequence number
    sent_packet.info.included_in_feedback = true;
    auto sent_msg = transport_feedback_adapter_.ProcessSentPacket(sent_packet);
    if (sent_msg) {
    }
  }

  void OnRtpPacket(const RtpPacketReceived& packet) {
    RTC_LOG(LS_INFO) << "OnRtpPacket: " << packet.size();

    ReceivedPacket packet_msg;
    packet_msg.send_time = packet.arrival_time();
    packet_msg.receive_time = packet.arrival_time();
    NetworkControlUpdate update =
        network_controller_->OnReceivedPacket(packet_msg);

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

  void StartNetworkControllerTask();

  std::unique_ptr<ModuleRtpRtcpImpl2> send_rtp_rtcp_;
  std::unique_ptr<ModuleRtpRtcpImpl2> receive_rtp_rtcp_;

  const Environment env_;

  const raw_ptr<DtlsSrtpTransport> dtls_srtp_transport_;

  const SequenceChecker sequence_checker_;
  uint16_t next_seq_num_ RTC_GUARDED_BY(sequence_checker_) = 0;
  uint32_t next_ts_ RTC_GUARDED_BY(sequence_checker_) = 10000;
  uint16_t next_transport_seq_num_ RTC_GUARDED_BY(sequence_checker_) = 0;

  std::unique_ptr<TaskQueueBase, TaskQueueDeleter>
      network_controller_task_queue_;
  RepeatingTaskHandle network_controller_repeating_task_;

  NetworkControllerConfig network_controller_initial_config_;
  std::unique_ptr<NetworkControllerInterface> network_controller_;
  std::unique_ptr<CongestionControlHandler> cc_handler_;
  TimeDelta network_controller_process_interval_;
  std::unique_ptr<ReceiveSideCongestionController> receive_side_cc_;

  TransportFeedbackDemuxer feedback_demuxer_;

  TransportFeedbackAdapter transport_feedback_adapter_;

  std::unique_ptr<internal::CallStats> call_stats_;
};

void DatagramConnectionInternal::RtpRtcpController::SendCombinedRtcpPacket(
    std::vector<std::unique_ptr<rtcp::RtcpPacket>> packets) {
  // ReceiveSideCongestionController prepares combined RTCP packets according
  // to RFC 8888.
  RTC_LOG(LS_INFO) << "SendCombinedRtcpPacket: " << packets.size();

  send_rtp_rtcp_->SendCombinedRtcpPacket(std::move(packets));
}

void DatagramConnectionInternal::RtpRtcpController::SendRemb(
    int64_t bitrate_bps,
    std::vector<uint32_t> ssrcs) {}

void DatagramConnectionInternal::RtpRtcpController::
    StartNetworkControllerTask() {
  network_controller_repeating_task_.Stop();
  if (network_controller_process_interval_.IsFinite()) {
    network_controller_repeating_task_ = RepeatingTaskHandle::DelayedStart(
        network_controller_task_queue_.get(),
        network_controller_process_interval_, [this]() {
          ProcessInterval msg;
          msg.at_time = env_.clock().CurrentTime();
          NetworkControlUpdate update =
              network_controller_->OnProcessInterval(msg);
          return network_controller_process_interval_;
        });
  }
}

DatagramConnectionInternal::DatagramConnectionInternal(
    const Environment& env,
    std::unique_ptr<PortAllocator> port_allocator,
    absl::string_view transport_name,
    bool ice_controlling,
    scoped_refptr<RTCCertificate> certificate,
    std::unique_ptr<Observer> observer,
    WireProtocol wire_protocol,
    std::unique_ptr<IceTransportInternal> custom_ice_transport_internal)
    : wire_protocol_(wire_protocol),
      observer_(std::move(observer)),
      port_allocator_(std::move(port_allocator)),
      transport_channel_(
          custom_ice_transport_internal
              ? std::move(custom_ice_transport_internal)
              : P2PTransportChannel::Create(
                    transport_name,
                    ICE_CANDIDATE_COMPONENT_RTP,
                    CreateIceTransportInit(env, port_allocator_.get()))),
      dtls_transport_(make_ref_counted<DtlsTransport>(
          CreateDtlsTransportInternal(env, transport_channel_.get()))),
      dtls_srtp_transport_(
          wire_protocol_ == WireProtocol::kDtlsSrtp
              ? std::make_unique<DtlsSrtpTransport>(/*rtcp_mux_enabled=*/true,
                                                    env.field_trials())
              : nullptr) {
  RTC_CHECK(observer_);

  if (wire_protocol_ == WireProtocol::kDtls) {
    dtls_transport_->internal()->RegisterReceivedPacketCallback(
        this, [this](PacketTransportInternal* transport,
                     const ReceivedIpPacket& packet) {
          this->OnDtlsPacket(
              CopyOnWriteBuffer(packet.payload().data(),
                                packet.payload().size()),
              packet.arrival_time().value_or(Timestamp::MinusInfinity()));
        });
  } else {
    dtls_srtp_transport_->SetDtlsTransports(dtls_transport_->internal(),
                                            /*rtcp_dtls_transport=*/nullptr);
  }

  dtls_transport_->ice_transport()->internal()->SubscribeCandidateGathered(
      std::bind_front(&DatagramConnectionInternal::OnCandidateGathered, this));

  if (wire_protocol_ == WireProtocol::kDtls) {
    dtls_transport_->internal()->SubscribeWritableState(
        this,
        [this](bool is_writable) { this->OnWritableStatePossiblyChanged(); });
  } else {
    dtls_srtp_transport_->SubscribeWritableState(
        this, [this](bool) { this->OnWritableStatePossiblyChanged(); });
  }

  transport_channel_->SubscribeIceTransportStateChanged(
      [this](IceTransportInternal* transport) {
        if (transport->GetIceTransportState() ==
            webrtc::IceTransportState::kFailed) {
          OnConnectionError();
        }
      });
  dtls_transport_->internal()->SubscribeDtlsHandshakeError(
      [this](webrtc::SSLHandshakeError) { OnConnectionError(); });

  // TODO(crbug.com/443019066): Bind to SetCandidateErrorCallback() and
  // propagate back to the Observer.
  constexpr int kIceUfragLength = 16;
  std::string ufrag = CreateRandomString(kIceUfragLength);
  std::string icepw = CreateRandomString(ICE_PWD_LENGTH);
  dtls_transport_->ice_transport()->internal()->SetIceParameters(
      IceParameters(ufrag, icepw,
                    /*ice_renomination=*/false));
  dtls_transport_->ice_transport()->internal()->SetIceRole(
      ice_controlling ? ICEROLE_CONTROLLING : ICEROLE_CONTROLLED);
  dtls_transport_->ice_transport()->internal()->MaybeStartGathering();

  if (wire_protocol_ == WireProtocol::kDtlsSrtp) {
    // Match everything for our fixed SSRC (should be everything).
    RtpDemuxerCriteria demuxer_criteria(/*mid=*/"");
    demuxer_criteria.ssrcs().insert(kDatagramConnectionSsrc);
    dtls_srtp_transport_->RegisterRtpDemuxerSink(demuxer_criteria, this);

    dtls_srtp_transport_->SubscribeSentPacket(
        this, [this](const SentPacketInfo& packet) { OnSentPacket(packet); });

    dtls_srtp_transport_->SubscribeRtcpPacketReceived(
        this, [this](CopyOnWriteBuffer* buffer, int64_t packet_time_ms) {
          OnRtcpPacket(buffer, packet_time_ms);
        });

    rtp_rtcp_controller_ =
        new RtpRtcpController(env, dtls_srtp_transport_.get());
  } else {
    dtls_transport_->ice_transport()->internal()->SubscribeSentPacket(
        this, [this](PacketTransportInternal*, const SentPacketInfo& packet) {
          OnSentPacket(packet);
        });
  }

  RTC_CHECK(dtls_transport_->internal()->SetLocalCertificate(certificate));
}

void DatagramConnectionInternal::SetRemoteIceParameters(
    const IceParameters& ice_parameters) {
  if (current_state_ != State::kActive) {
    // TODO(crbug.com/443019066): Propagate an error back to the caller.
    return;
  }

  dtls_transport_->ice_transport()->internal()->SetRemoteIceParameters(
      ice_parameters);
}

void DatagramConnectionInternal::AddRemoteCandidate(
    const Candidate& candidate) {
  if (current_state_ != State::kActive) {
    // TODO(crbug.com/443019066): Propagate an error back to the caller.
    return;
  }

  dtls_transport_->ice_transport()->internal()->AddRemoteCandidate(candidate);
}

bool DatagramConnectionInternal::Writable() {
  if (current_state_ != State::kActive) {
    return false;
  }
  if (wire_protocol_ == WireProtocol::kDtls) {
    return dtls_transport_->internal()->writable();
  }
  return dtls_transport_->ice_transport()->internal()->writable() &&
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
  dtls_transport_->internal()->SetRemoteParameters(digestAlgorithm, digest,
                                                   digest_len, mapped_ssl_role);
}

void DatagramConnectionInternal::SendPackets(
    ArrayView<PacketSendParameters> packets) {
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

  AsyncSocketPacketOptions options;
  options.packet_id = packet.id;
  options.batchable = true;
  options.last_packet_in_batch = last_packet_in_batch;

  if (wire_protocol_ == WireProtocol::kDtls) {
    // Directly send the payload inside a DTLS packet.
    dtls_transport_->internal()->SendPacket(
        reinterpret_cast<const char*>(packet.payload.data()),
        packet.payload.size(), options);
    return;
  }

  if (!dtls_srtp_transport_->IsSrtpActive()) {
    // TODO(crbug.com/443019066): Propagate an error back to the caller.
    RTC_LOG(LS_ERROR) << "Dropping packet on non-active DTLS";
    DispatchSendOutcome(packet.id, Observer::SendOutcome::Status::kNotSent);
    return;
  }

  ArrayView<const uint8_t> packet_view(packet.payload.data(),
                                       packet.payload.size());

  rtp_rtcp_controller_->SendPacket(packet_view);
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
  observer_->OnPacketReceived(packet.payload(), metadata);
  rtp_rtcp_controller_->OnRtpPacket(packet);
}

void DatagramConnectionInternal::OnRtcpPacket(CopyOnWriteBuffer* packet,
                                              int64_t packet_time_us) {
  rtp_rtcp_controller_->OnRtcpPacket(packet, packet_time_us);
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
