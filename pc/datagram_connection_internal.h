/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef PC_DATAGRAM_CONNECTION_INTERNAL_H_
#define PC_DATAGRAM_CONNECTION_INTERNAL_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/array_view.h"
#include "api/call/transport.h"
#include "api/candidate.h"
#include "api/datagram_connection.h"
#include "api/environment/environment.h"
#include "api/scoped_refptr.h"
#include "api/sequence_checker.h"
#include "api/transport/bitrate_settings.h"
#include "api/transport/network_control.h"
#include "api/units/timestamp.h"
#include "call/rtp_packet_sink_interface.h"
#include "modules/congestion_controller/include/receive_side_congestion_controller.h"
#include "modules/congestion_controller/rtp/control_handler.h"
#include "modules/congestion_controller/rtp/transport_feedback_adapter.h"
#include "modules/congestion_controller/rtp/transport_feedback_demuxer.h"
#include "modules/rtp_rtcp/include/rtp_rtcp_defines.h"
#include "modules/rtp_rtcp/source/rtp_rtcp_impl2.h"
#include "p2p/base/ice_transport_internal.h"
#include "p2p/base/packet_transport_internal.h"
#include "p2p/base/port_allocator.h"
#include "p2p/base/transport_description.h"
#include "pc/dtls_srtp_transport.h"
#include "pc/dtls_transport.h"
#include "rtc_base/checks.h"
#include "rtc_base/copy_on_write_buffer.h"
#include "rtc_base/network/sent_packet.h"
#include "rtc_base/rtc_certificate.h"
#include "rtc_base/system/rtc_export.h"
#include "rtc_base/task_utils/repeating_task.h"
#include "rtc_base/thread_annotations.h"
#include "video/call_stats2.h"

namespace webrtc {

class RemoteBitrateObserverImpl : public webrtc::RemoteBitrateObserver {
 public:
  RemoteBitrateObserverImpl() : last_bitrate_bps_(0), bitrate_updated_(false) {}

  void Update(webrtc::NetworkControlUpdate update) {
    if (update.target_rate) {
      last_bitrate_bps_ = update.target_rate->target_rate.bps();
      bitrate_updated_ = true;
    }
  }

  void OnReceiveBitrateChanged(const std::vector<uint32_t>& ssrcs,
                               uint32_t bitrate) override {
    RTC_LOG(LS_INFO) << "OnReceiveBitrateChanged: " << ssrcs.size()
                     << ", bitrate: " << bitrate;
  }

  uint32_t last_bitrate_bps() const { return last_bitrate_bps_; }

  bool GetAndResetBitrateUpdated() {
    bool bitrate_updated = bitrate_updated_;
    bitrate_updated_ = false;
    return bitrate_updated;
  }

 private:
  uint32_t last_bitrate_bps_;
  bool bitrate_updated_;
};

class RtcpRttStatsImpl : public RtcpRttStats {
 public:
  void OnRttUpdate(int64_t rtt) override {
    // Handle RTT update.
    RTC_LOG(LS_INFO) << "OnRttUpdate: " << rtt;
  }
};

class RtcpLossNotificationObserverImpl : public RtcpLossNotificationObserver {
 public:
  void OnReceivedLossNotification(uint32_t ssrc,
                                  uint16_t seq_num_of_last_decodable,
                                  uint16_t seq_num_of_last_received,
                                  bool decodability_flag) override {
    // Handle the loss notification.
    RTC_LOG(LS_INFO) << "OnReceivedLossNotification: " << ssrc
                     << ", seq_num_of_last_decodable: "
                     << seq_num_of_last_decodable
                     << ", seq_num_of_last_received: "
                     << seq_num_of_last_received
                     << ", decodability_flag: " << decodability_flag;
  }
};

class NetworkLinkRtcpObserverImpl : public NetworkLinkRtcpObserver {
 public:
  NetworkLinkRtcpObserverImpl(
      raw_ptr<TransportFeedbackAdapter> transport_feedback_adapter,
      raw_ptr<TransportFeedbackDemuxer> feedback_demuxer,
      raw_ptr<RemoteBitrateObserverImpl> bitrate_observer)
      : transport_feedback_adapter_(transport_feedback_adapter),
        feedback_demuxer_(feedback_demuxer),
        bitrate_observer_(bitrate_observer) {}

  void OnTransportFeedback(Timestamp receive_time,
                           const rtcp::TransportFeedback& feedback) override {
    // Handle transport feedback.
    RTC_LOG(LS_INFO) << "OnTransportFeedback: " << receive_time
                     << ", BlockLength(): " << feedback.BlockLength();
  }

  // RFC 8888 congestion control feedback.
  void OnCongestionControlFeedback(
      Timestamp receive_time,
      const rtcp::CongestionControlFeedback& feedback) override {
    // Handle congestion control feedback.
    RTC_LOG(LS_INFO) << "OnCongestionControlFeedback: " << receive_time
                     << ", BlockLength(): " << feedback.BlockLength();

    auto feedback_msg =
        transport_feedback_adapter_->ProcessCongestionControlFeedback(
            feedback, receive_time);
    if (feedback_msg) {
      feedback_demuxer_->OnTransportFeedback(*feedback_msg);
      bitrate_observer_->Update(
          network_controller_->OnTransportPacketsFeedback(*feedback_msg));
    }
  }

  void SetNetworkController(
      raw_ptr<NetworkControllerInterface> network_controller) {
    network_controller_ = network_controller;
  }

 private:
  raw_ptr<TransportFeedbackAdapter> transport_feedback_adapter_;
  raw_ptr<TransportFeedbackDemuxer> feedback_demuxer_;
  raw_ptr<RemoteBitrateObserverImpl> bitrate_observer_;
  raw_ptr<NetworkControllerInterface> network_controller_;
};

class BitrateStatisticsObserverImpl : public BitrateStatisticsObserver {
 public:
  explicit BitrateStatisticsObserverImpl(const Environment& env) : env_(env) {}

  void Notify(uint32_t total_bitrate_bps,
              uint32_t retransmit_bitrate_bps,
              uint32_t ssrc) override {
    RTC_LOG(LS_INFO) << "BitrateStatisticsObserverImpl - Notify: "
                     << total_bitrate_bps
                     << ", retransmit_bitrate_bps: " << retransmit_bitrate_bps
                     << ", ssrc: " << ssrc;

    NetworkControlUpdate update =
        static_cast<GoogCcNetworkController*>(network_controller_)
            ->GetNetworkState(env_.clock().CurrentTime());

    if (total_bitrate_bps > update.target_rate->target_rate.bps()) {
      RTC_LOG(LS_INFO)
          << "Current bitrate is higher than estimated target rate."
          << " current: " << total_bitrate_bps
          << ", target: " << update.target_rate->target_rate.bps();
    }
  }

  void SetNetworkController(
      raw_ptr<NetworkControllerInterface> network_controller) {
    network_controller_ = network_controller;
  }

 private:
  const Environment env_;
  raw_ptr<NetworkControllerInterface> network_controller_;
};

class TransportImpl : public Transport {
 public:
  explicit TransportImpl(raw_ptr<DtlsSrtpTransport> dtls_srtp_transport)
      : dtls_srtp_transport_(dtls_srtp_transport) {}

  bool SendRtp(ArrayView<const uint8_t> packet, const PacketOptions& options) {
    RTC_LOG(LS_INFO) << "SendRtp: " << packet.size();

    const size_t kMaxRtpPacketLen = 2048;

    CopyOnWriteBuffer buffer(reinterpret_cast<const uint8_t*>(packet.data()),
                             packet.size(), kMaxRtpPacketLen);
    // Provide the flag PF_SRTP_BYPASS as these packets are being encrypted by
    // SRTP, so should bypass DTLS encryption.
    dtls_srtp_transport_->SendRtpPacket(&buffer, AsyncSocketPacketOptions(),
                                        /*flags=*/PF_SRTP_BYPASS);

    return true;
  }

  bool SendRtcp(ArrayView<const uint8_t> packet, const PacketOptions& options) {
    RTC_LOG(LS_INFO) << "SendRtcp: " << packet.size();

    const size_t kMaxRtpPacketLen = 2048;

    CopyOnWriteBuffer buffer(reinterpret_cast<const uint8_t*>(packet.data()),
                             packet.size(), kMaxRtpPacketLen);
    // Provide the flag PF_SRTP_BYPASS as these packets are being encrypted by
    // SRTP, so should bypass DTLS encryption.
    dtls_srtp_transport_->SendRtcpPacket(&buffer, AsyncSocketPacketOptions(),
                                         /*flags=*/PF_SRTP_BYPASS);

    return true;
  }

 private:
  const raw_ptr<DtlsSrtpTransport> dtls_srtp_transport_;
};

class RTC_EXPORT DatagramConnectionInternal : public DatagramConnection,
                                              public RtpPacketSinkInterface {
 public:
  DatagramConnectionInternal(const Environment& env,
                             std::unique_ptr<PortAllocator> port_allocator,
                             absl::string_view transport_name,
                             bool ice_controlling,
                             scoped_refptr<RTCCertificate> certificate,
                             std::unique_ptr<Observer> observer,
                             WireProtocol wire_protocol,
                             std::unique_ptr<IceTransportInternal>
                                 custom_ice_transport_internal = nullptr);

  void SetRemoteIceParameters(const IceParameters& ice_parameters) override;
  void AddRemoteCandidate(const Candidate& candidate) override;
  bool Writable() override;
  void SetRemoteDtlsParameters(absl::string_view digestAlgorithm,
                               const uint8_t* digest,
                               size_t digest_len,
                               SSLRole ssl_role) override;
  void SendPackets(ArrayView<PacketSendParameters> packets) override;

  void Terminate(
      absl::AnyInvocable<void()> terminate_complete_callback) override;

  void OnCandidateGathered(IceTransportInternal* ice_transport,
                           const Candidate& candidate);

  void OnWritableStatePossiblyChanged();
  void OnTransportWritableStateChanged(PacketTransportInternal*);
  void OnConnectionError();

  // RtpPacketSinkInterface
  void OnRtpPacket(const RtpPacketReceived& packet) override;

  void OnRtcpPacket(CopyOnWriteBuffer* packet, int64_t packet_time_us);

  void OnDtlsPacket(CopyOnWriteBuffer packet, Timestamp receive_time);

  void OnSentPacket(const SentPacketInfo& packet);

#if RTC_DCHECK_IS_ON
  DtlsSrtpTransport* GetDtlsSrtpTransportForTesting() {
    return dtls_srtp_transport_.get();
  }
#endif

 private:
  void DispatchSendOutcome(PacketId id, Observer::SendOutcome::Status status);
  void SendSinglePacket(const PacketSendParameters& packet,
                        bool last_packet_in_batch);

  void SendCombinedRtcpPacket(
      std::vector<std::unique_ptr<rtcp::RtcpPacket>> packets);

  void SendRemb(int64_t bitrate_bps, std::vector<uint32_t> ssrcs);

  void OnRttUpdate(Timestamp receive_time, TimeDelta rtt);

  void OnTransportLossReport(Timestamp receive_time,
                             std::vector<uint64_t> data);

  void StartNetworkControllerTask();

  enum class State { kActive, kTerminated };
  State current_state_ = State::kActive;

  const WireProtocol wire_protocol_;

  // Must be before Transport types, to ensure it outlives them.
  const std::unique_ptr<Observer> observer_;

  // Note the destruction order of these transport objects must be preserved.
  const std::unique_ptr<PortAllocator> port_allocator_;
  const std::unique_ptr<IceTransportInternal> transport_channel_;
  const scoped_refptr<DtlsTransport> dtls_transport_;
  const std::unique_ptr<DtlsSrtpTransport> dtls_srtp_transport_;

  std::unique_ptr<ModuleRtpRtcpImpl2> send_rtp_rtcp_;
  std::unique_ptr<ModuleRtpRtcpImpl2> receive_rtp_rtcp_;

  const Environment env_;

  bool last_writable_state_ = false;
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

  RemoteBitrateObserverImpl bitrate_observer_;
  TransportFeedbackDemuxer feedback_demuxer_;

  TransportFeedbackAdapter transport_feedback_adapter_;

  RtcpRttStatsImpl rtt_stats_;
  RtcpLossNotificationObserverImpl loss_notification_observer_;
  NetworkLinkRtcpObserverImpl network_link_rtcp_observer_;
  BitrateStatisticsObserverImpl bitrate_statistics_observer_;
  TransportImpl transport_;
  std::unique_ptr<internal::CallStats> call_stats_;
};

}  // namespace webrtc
#endif  // PC_DATAGRAM_CONNECTION_INTERNAL_H_
