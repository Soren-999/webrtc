/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/receiver.h"

#include <cstdint>

#include "absl/base/nullability.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"
#include "video/timing/simulator/assembler.h"
#include "video/timing/simulator/rtp_packet_simulator.h"

namespace webrtc::video_timing_simulator {

Receiver::Receiver(uint32_t ssrc,
                   uint32_t rtx_ssrc,
                   Assembler* absl_nonnull assembler)
    : ssrc_(ssrc),
      rtx_ssrc_(rtx_ssrc),
      adapter_(assembler),
      rtx_receive_stream_(&adapter_,
                          /*associated_payload_types=*/{},
                          ssrc) {
  RTC_DCHECK_NE(ssrc_, rtx_ssrc_);
}

Receiver::~Receiver() = default;

void Receiver::InsertSimulatedPacket(
    const RtpPacketSimulator::SimulatedPacket& simulated_packet) {
  uint32_t packet_ssrc = simulated_packet.rtp_packet.Ssrc();
  bool is_video = (packet_ssrc == ssrc_);
  bool is_rtx = (packet_ssrc == rtx_ssrc_);
  if (!is_video && !is_rtx) {
    RTC_LOG(LS_WARNING) << "Received packet with ssrc=" << packet_ssrc
                        << " that was neither video (ssrc=" << ssrc_
                        << ") nor RTX (rtx_ssrc=" << rtx_ssrc_ << ")";
    return;
  }
  if (is_rtx) {
    if (!simulated_packet.has_rtx_osn) {
      RTC_LOG(LS_INFO) << "RTX packet without RTX OSN received. Discarding";
    }
    InsertRtxPacket(simulated_packet.rtp_packet);
    return;
  }
  InsertVideoPacket(simulated_packet.rtp_packet);
}

void Receiver::InsertVideoPacket(const RtpPacketReceived& rtp_packet) {
  RTC_DCHECK_EQ(rtp_packet.Ssrc(), ssrc_);
  adapter_.OnRtpPacket(rtp_packet);
}

void Receiver::InsertRtxPacket(const RtpPacketReceived& rtp_packet) {
  RTC_DCHECK_EQ(rtp_packet.Ssrc(), rtx_ssrc_);
  rtx_receive_stream_.OnRtpPacket(rtp_packet);
}

}  // namespace webrtc::video_timing_simulator
