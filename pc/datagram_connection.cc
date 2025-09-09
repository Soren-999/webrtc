/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "pc/datagram_connection.h"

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

const uint32_t kSsrc = 0x1234;
}

DatagramConnection::DatagramConnection(
    const webrtc::Environment& env,
    std::unique_ptr<webrtc::PortAllocator> port_allocator,
    absl::string_view transport_name,
    bool ice_controlling,
    webrtc::scoped_refptr<webrtc::RTCCertificate> certificate,
    std::unique_ptr<Observer> observer)
    : port_allocator_(std::move(port_allocator)),
      observer_(std::move(observer)) {
  webrtc::IceTransportInit init(env);
  init.set_port_allocator(port_allocator_.get());

  transport_channel_ = webrtc::P2PTransportChannel::Create(
      transport_name, webrtc::ICE_CANDIDATE_COMPONENT_RTP, std::move(init));

  std::unique_ptr<webrtc::DtlsTransportInternal> dtls_transport_internal =
      std::make_unique<webrtc::DtlsTransportInternalImpl>(
          env, transport_channel_.get(), webrtc::CryptoOptions{},
          /*ssl_max_version=*/webrtc::SSL_PROTOCOL_DTLS_12);

  dtls_srtp_transport_ = std::make_unique<webrtc::DtlsSrtpTransport>(
      /*rtcp_mux_enabled=*/true, env.field_trials());

  dtls_srtp_transport_->SetDtlsTransports(dtls_transport_internal.get(),
                                          /*rtcp_dtls_transport=*/nullptr);

  dtls_transport_ = webrtc::make_ref_counted<webrtc::DtlsTransport>(
      std::move(dtls_transport_internal));

  dtls_transport_->ice_transport()->internal()->SignalCandidateGathered.connect(
      this, &DatagramConnection::OnCandidateGathered);

  dtls_transport_->ice_transport()->internal()->SetCandidateErrorCallback(
      [](webrtc::IceTransportInternal*,
         const webrtc::IceCandidateErrorEvent& error_event) {
        RTC_LOG(LS_ERROR) << "Candidate error !!! " << error_event.address
                          << ":" << error_event.port << " "
                          << error_event.error_text;
      });
  constexpr int kIceUfragLength = 16;
  std::string ufrag = webrtc::CreateRandomString(kIceUfragLength);
  std::string icepw = webrtc::CreateRandomString(webrtc::ICE_PWD_LENGTH);
  dtls_transport_->ice_transport()->internal()->SetIceParameters(
      webrtc::IceParameters(ufrag, icepw,
                            /*ice_renomination=*/false));
  dtls_transport_->ice_transport()->internal()->SetIceRole(
      ice_controlling ? webrtc::ICEROLE_CONTROLLING
                      : webrtc::ICEROLE_CONTROLLED);
  dtls_transport_->ice_transport()->internal()->MaybeStartGathering();

  // Match everything for our fixed SSRC (should be everything).
  webrtc::RtpDemuxerCriteria demuxer_criteria(/*mid=*/"");
  demuxer_criteria.ssrcs().insert(kSsrc);

  dtls_srtp_transport_->RegisterRtpDemuxerSink(demuxer_criteria, this);

  RTC_CHECK(dtls_transport_->internal()->SetLocalCertificate(certificate));
}

void DatagramConnection::SetRemoteIceParameters(
    const webrtc::IceParameters& ice_parameters) {
  dtls_transport_->ice_transport()->internal()->SetRemoteIceParameters(
      ice_parameters);
}

void DatagramConnection::AddRemoteCandidate(
    const webrtc::Candidate& candidate) {
  dtls_transport_->ice_transport()->internal()->AddRemoteCandidate(candidate);
}

bool DatagramConnection::Writable() {
  return dtls_transport_->ice_transport()->internal()->writable();
}

void DatagramConnection::SetRemoteDtlsParameters(
    absl::string_view digestAlgorithm,
    const uint8_t* digest,
    size_t digest_len,
    webrtc::SSLRole ssl_role) {
  dtls_transport_->internal()->SetRemoteParameters(digestAlgorithm, digest,
                                                   digest_len, ssl_role);
}

typedef struct {
  unsigned char cc : 4;      /* CSRC count             */
  unsigned char x : 1;       /* header extension flag  */
  unsigned char p : 1;       /* padding flag           */
  unsigned char version : 2; /* protocol version       */
  unsigned char pt : 7;      /* payload type           */
  unsigned char m : 1;       /* marker bit             */
  uint16_t seq;              /* sequence number        */
  uint32_t ts;               /* timestamp              */
  uint32_t ssrc;             /* synchronization source */
} srtp_hdr_t;

void DatagramConnection::SendPacket(const uint8_t* data, size_t length) {
  if (!dtls_srtp_transport_->IsSrtpActive()) {
    RTC_LOG(LS_ERROR) << "Dropping packet on non-active DTLS";
    return;
  }
  auto buffer = webrtc::CopyOnWriteBuffer(
      /*size=*/0, /*capacity=*/length + sizeof(srtp_hdr_t) + 10);
  srtp_hdr_t header;
  header.cc = 0;
  header.x = 0;
  header.p = 0;
  header.version = 2;
  header.pt = 0;
  header.m = 0;
  webrtc::ByteWriter<uint16_t>::WriteBigEndian((uint8_t*)&header.seq,
                                               next_seq_num_++);
  webrtc::ByteWriter<uint32_t>::WriteBigEndian((uint8_t*)&header.ssrc, kSsrc);
  webrtc::ByteWriter<uint32_t>::WriteBigEndian((uint8_t*)&header.ts,
                                               next_ts_++);
  buffer.AppendData((const uint8_t*)&header, sizeof(srtp_hdr_t));
  buffer.AppendData(data, length);
  dtls_srtp_transport_->SendRtpPacket(&buffer,
                                      webrtc::AsyncSocketPacketOptions(),
                                      /*flags=*/webrtc::PF_SRTP_BYPASS);
}

void DatagramConnection::OnCandidateGathered(
    webrtc::IceTransportInternal* ice_transport,
    const webrtc::Candidate& candidate) {
  if (candidate.protocol() != "udp") {
    // TODO: Don't collect non-udp candidates...
    // Log that we're discarding this candidate
    RTC_LOG(LS_WARNING) << "Discarding candidate with unsupported protocol: "
                        << candidate.protocol() << ", " << candidate.ToString();
    return;
  }
  observer_->OnCandidateGathered(ice_transport, candidate);
}

void DatagramConnection::OnRtpPacket(const webrtc::RtpPacketReceived& packet) {
  observer_->OnPacketReceived(packet.payload());
}

}  // namespace webrtc
