/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "pc/srtp_feedback_provider.h"

#include <cstddef>
#include <cstdint>
#include <utility>
#include <vector>

#include "api/transport/network_types.h"
#include "api/units/data_size.h"
#include "api/units/timestamp.h"
#include "modules/rtp_rtcp/source/rtcp_packet/common_header.h"
#include "modules/rtp_rtcp/source/rtcp_packet/congestion_control_feedback.h"
#include "modules/rtp_rtcp/source/rtp_packet.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"

namespace webrtc {

SrtpFeedbackProvider::SrtpFeedbackProvider(
    const Environment& env,
    std::function<void(std::vector<std::unique_ptr<rtcp::RtcpPacket>>)>
        rtcp_send_callback)
    : feedback_generator_(env, std::move(rtcp_send_callback)) {}

void SrtpFeedbackProvider::OnPacketSent(ArrayView<const uint8_t> packet,
                                        Timestamp send_time) {
  RtpPacket rtp_header;
  if (!rtp_header.Parse(packet.data(), packet.size())) {
    return;
  }
  uint32_t ssrc = rtp_header.Ssrc();
  uint16_t rtp_seq = rtp_header.SequenceNumber();
  if (sent_packets_.size() >= kMaxTracked) {
    sent_packets_.erase(sent_packets_.begin());
  }
  sent_packets_.insert_or_assign(
      {ssrc, rtp_seq}, SentInfo{send_time, DataSize::Bytes(packet.size()),
                                next_sequence_number_++});
}

std::vector<PacketResult> SrtpFeedbackProvider::OnFeedbackReceived(
    ArrayView<const uint8_t> packet,
    Timestamp now) {
  bool found_ccf = false;
  std::vector<PacketResult> results;
  const uint8_t* ptr = packet.data();
  size_t remaining = packet.size();
  while (remaining >= rtcp::CommonHeader::kHeaderSizeBytes) {
    rtcp::CommonHeader header;
    if (!header.Parse(ptr, remaining)) {
      break;
    }
    if (header.type() == 205 && header.fmt() == 11) {
      rtcp::CongestionControlFeedback ccf;
      if (ccf.Parse(header)) {
        for (const auto& pkt : ccf.packets()) {
          PacketResult result;
          auto it = sent_packets_.find({pkt.ssrc, pkt.sequence_number});
          if (it != sent_packets_.end()) {
            result.sent_packet.send_time = it->second.send_time;
            result.sent_packet.size = it->second.size;
            result.sent_packet.sequence_number = it->second.sequence_number;
            result.rtp_packet_info = PacketResult::RtpPacketInfo{
                pkt.ssrc, pkt.sequence_number, /*is_retransmission=*/false};
          }
          if (pkt.received()) {
            result.receive_time = now + pkt.arrival_time_offset;
          } else {
            result.receive_time = Timestamp::PlusInfinity();
          }
          results.push_back(result);
        }
        found_ccf = true;
      }
    }
    ptr += header.packet_size();
    remaining -= header.packet_size();
  }
  return found_ccf ? results : std::vector<PacketResult>{};
}

void SrtpFeedbackProvider::OnPacketReceived(ArrayView<const uint8_t> packet,
                                            Timestamp now) {
  RtpPacketReceived rtp_packet;
  if (!rtp_packet.Parse(packet.data(), packet.size())) {
    return;
  }
  rtp_packet.set_arrival_time(now);
  feedback_generator_.OnReceivedPacket(rtp_packet);
  feedback_generator_.Process(now);
}

}  // namespace webrtc
