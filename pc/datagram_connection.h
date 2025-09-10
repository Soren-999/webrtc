/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef PC_DATAGRAM_CONNECTION_H_
#define PC_DATAGRAM_CONNECTION_H_

#include <memory>

#include "api/environment/environment.h"
#include "api/ref_count.h"
#include "call/rtp_packet_sink_interface.h"
#include "p2p/base/p2p_transport_channel.h"
#include "p2p/base/port_allocator.h"
#include "pc/dtls_srtp_transport.h"
#include "pc/dtls_transport.h"
#include "rtc_base/system/rtc_export.h"
#include "rtc_base/thread_annotations.h"

namespace webrtc {

class RTC_EXPORT DatagramConnection : public RefCountInterface,
                                      public sigslot::has_slots<>,
                                      public webrtc::RtpPacketSinkInterface {
 public:
  class Observer {
   public:
    virtual ~Observer() = default;
    virtual void OnCandidateGathered(
        webrtc::IceTransportInternal* ice_transport,
        const webrtc::Candidate& candidate) = 0;
    virtual void OnPacketReceived(ArrayView<const uint8_t> data) = 0;
  };

  DatagramConnection(const webrtc::Environment& env,
                     std::unique_ptr<webrtc::PortAllocator> port_allocator,
                     absl::string_view transport_name,
                     bool ice_controlling,
                     webrtc::scoped_refptr<webrtc::RTCCertificate> certificate,
                     std::unique_ptr<Observer> observer);

  ~DatagramConnection() override {
    dtls_srtp_transport_->UnregisterRtpDemuxerSink(this);
  }

  void SetRemoteIceParameters(const webrtc::IceParameters& ice_parameters);
  void AddRemoteCandidate(const webrtc::Candidate& candidate);
  bool Writable();
  void SetRemoteDtlsParameters(absl::string_view digestAlgorithm,
                               const uint8_t* digest,
                               size_t digest_len,
                               webrtc::SSLRole ssl_role);
  void SendPacket(ArrayView<const uint8_t> data) RTC_RUN_ON(sequence_checker_);

  void OnCandidateGathered(webrtc::IceTransportInternal* ice_transport,
                           const webrtc::Candidate& candidate);

  // RtpPacketSinkInterface
  void OnRtpPacket(const webrtc::RtpPacketReceived& packet) override;

 private:
  const std::unique_ptr<webrtc::PortAllocator> port_allocator_;
  const std::unique_ptr<webrtc::P2PTransportChannel> transport_channel_;
  const std::unique_ptr<webrtc::DtlsSrtpTransport> dtls_srtp_transport_;
  const webrtc::scoped_refptr<webrtc::DtlsTransport> dtls_transport_;

  const std::unique_ptr<Observer> observer_;

  const SequenceChecker sequence_checker_;
  uint16_t next_seq_num_ RTC_GUARDED_BY(sequence_checker_) = 0;
  uint32_t next_ts_ RTC_GUARDED_BY(sequence_checker_) = 10000;
};

}  // namespace webrtc
#endif  // PC_DATAGRAM_CONNECTION_H_
