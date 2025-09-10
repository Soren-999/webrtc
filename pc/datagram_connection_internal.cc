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

#include <string>
#include <utility>

#include "api/ice_transport_interface.h"
#include "modules/rtp_rtcp/source/byte_io.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "p2p/base/p2p_constants.h"
#include "p2p/base/p2p_transport_channel.h"
#include "p2p/base/port.h"
#include "p2p/dtls/dtls_transport.h"
#include "rtc_base/crypto_random.h"
#include "rtc_base/logging.h"
#include "rtc_base/ssl_stream_adapter.h"

namespace webrtc {
namespace {
// Fixed SSRC for DatagramConnections. Transport won't be shared with any
// other streams, so a single fixed SSRC is safe.
constexpr uint32_t kDatagramConnectionSsrc = 0;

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
    P2PTransportChannel* transport_channel) {
  return std::make_unique<DtlsTransportInternalImpl>(
      env, transport_channel, CryptoOptions{},
      /*ssl_max_version=*/SSL_PROTOCOL_DTLS_13);
}
}  // namespace

DatagramConnectionInternal::DatagramConnectionInternal(
    const Environment& env,
    std::unique_ptr<PortAllocator> port_allocator,
    absl::string_view transport_name,
    bool ice_controlling,
    scoped_refptr<RTCCertificate> certificate,
    std::unique_ptr<Observer> observer)
    : port_allocator_(std::move(port_allocator)),
      transport_channel_(P2PTransportChannel::Create(
          transport_name,
          ICE_CANDIDATE_COMPONENT_RTP,
          CreateIceTransportInit(env, port_allocator_.get()))),
      dtls_srtp_transport_(std::make_unique<DtlsSrtpTransport>(
          /*rtcp_mux_enabled=*/true,
          env.field_trials())),
      dtls_transport_(make_ref_counted<DtlsTransport>(
          CreateDtlsTransportInternal(env, transport_channel_.get()))),
      observer_(std::move(observer)) {
  RTC_CHECK(observer_);

  dtls_srtp_transport_->SetDtlsTransports(dtls_transport_->internal(),
                                          /*rtcp_dtls_transport=*/nullptr);

  dtls_transport_->ice_transport()->internal()->SignalCandidateGathered.connect(
      this, &DatagramConnectionInternal::OnCandidateGathered);

  dtls_transport_->ice_transport()->internal()->SetCandidateErrorCallback(
      [](IceTransportInternal*, const IceCandidateErrorEvent& error_event) {
        RTC_LOG(LS_ERROR) << "Candidate error !!! " << error_event.address
                          << ":" << error_event.port << " "
                          << error_event.error_text;
      });
  constexpr int kIceUfragLength = 16;
  std::string ufrag = CreateRandomString(kIceUfragLength);
  std::string icepw = CreateRandomString(ICE_PWD_LENGTH);
  dtls_transport_->ice_transport()->internal()->SetIceParameters(
      IceParameters(ufrag, icepw,
                    /*ice_renomination=*/false));
  dtls_transport_->ice_transport()->internal()->SetIceRole(
      ice_controlling ? ICEROLE_CONTROLLING : ICEROLE_CONTROLLED);
  dtls_transport_->ice_transport()->internal()->MaybeStartGathering();

  // Match everything for our fixed SSRC (should be everything).
  RtpDemuxerCriteria demuxer_criteria(/*mid=*/"");
  demuxer_criteria.ssrcs().insert(kDatagramConnectionSsrc);

  dtls_srtp_transport_->RegisterRtpDemuxerSink(demuxer_criteria, this);

  RTC_CHECK(dtls_transport_->internal()->SetLocalCertificate(certificate));
}

void DatagramConnectionInternal::SetRemoteIceParameters(
    const IceParameters& ice_parameters) {
  dtls_transport_->ice_transport()->internal()->SetRemoteIceParameters(
      ice_parameters);
}

void DatagramConnectionInternal::AddRemoteCandidate(
    const Candidate& candidate) {
  dtls_transport_->ice_transport()->internal()->AddRemoteCandidate(candidate);
}

bool DatagramConnectionInternal::Writable() {
  return dtls_transport_->ice_transport()->internal()->writable();
}

void DatagramConnectionInternal::SetRemoteDtlsParameters(
    absl::string_view digestAlgorithm,
    const uint8_t* digest,
    size_t digest_len,
    DatagramConnection::SSLRole ssl_role) {
  webrtc::SSLRole mapped_ssl_role =
      ssl_role == DatagramConnection::SSLRole::kClient ? SSL_CLIENT
                                                       : SSL_SERVER;
  dtls_transport_->internal()->SetRemoteParameters(digestAlgorithm, digest,
                                                   digest_len, mapped_ssl_role);
}

void DatagramConnectionInternal::SendPacket(ArrayView<const uint8_t> data) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  if (!dtls_srtp_transport_->IsSrtpActive()) {
    RTC_LOG(LS_ERROR) << "Dropping packet on non-active DTLS";
    return;
  }
  RtpPacket packet;
  packet.SetSequenceNumber(next_seq_num_++);
  packet.SetTimestamp(next_ts_++);
  packet.SetSsrc(kDatagramConnectionSsrc);
  packet.SetPayload(data);
  CopyOnWriteBuffer buffer = packet.Buffer();
  // Provide the flag PF_SRTP_BYPASS show these packets are being encrypted by
  // SRTP so should bypass DTLS encryption.
  dtls_srtp_transport_->SendRtpPacket(&buffer, AsyncSocketPacketOptions(),
                                      /*flags=*/PF_SRTP_BYPASS);
}

void DatagramConnectionInternal::OnCandidateGathered(
    IceTransportInternal*,
    const Candidate& candidate) {
  observer_->OnCandidateGathered(candidate);
}

void DatagramConnectionInternal::OnRtpPacket(const RtpPacketReceived& packet) {
  observer_->OnPacketReceived(packet.payload());
}

}  // namespace webrtc
