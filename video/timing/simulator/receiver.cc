/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/receiver.h"

#include <cstdint>
#include <map>

#include "absl/base/nullability.h"
#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"
#include "video/timing/simulator/rtp_packet_simulator.h"

namespace webrtc::video_timing_simulator {

namespace {

// The RtcEventLog currently does not encode the RTX pt<->apt mapping. That is
// kind of fine for our application though, since we don't necessarily care
// about codec type in the "decoder". So in order to satisfy `RtxReceiveStream`,
// we just make up an RTX pt<->apt mapping here. It may or may not be correct.
std::map<int, int> BuildHeuristicPtToAptMap() {
  // We guess the mapping from the (current) default behaviour of libwebrtc to
  // allocate the pt as apt+1. See third_party/webrtc/pc/g3doc/rtp.md for
  // the allowed ranges.
  std::map<int, int> pt_to_apt;
  for (int apt = 35; apt < 63; apt += 2) {
    int pt = apt + 1;
    pt_to_apt[pt] = apt;
  }
  for (int apt = 96; apt < 127; apt += 2) {
    int pt = apt + 1;
    pt_to_apt[pt] = apt;
  }
  return pt_to_apt;
}

}  // namespace

Receiver::Receiver(const Environment& env,
                   uint32_t ssrc,
                   uint32_t rtx_ssrc,
                   ReceivedPacketCallback* absl_nonnull received_packet_cb)
    : env_(env),
      ssrc_(ssrc),
      rtx_ssrc_(rtx_ssrc),
      adapter_(received_packet_cb),
      rtx_receive_stream_(
          env_,
          &adapter_,
          /*associated_payload_types=*/BuildHeuristicPtToAptMap(),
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
                        << " that was neither video [ssrc=" << ssrc_
                        << "] nor RTX [rtx_ssrc=" << rtx_ssrc_ << "]"
                        << " (simulated_ts=" << env_.clock().CurrentTime()
                        << ")";
    return;
  }
  if (is_rtx) {
    if (!simulated_packet.has_rtx_osn) {
      RTC_LOG(LS_INFO) << "RTX packet without RTX OSN received. Discarding it.";
      return;
    }
    InsertRtxPacket(simulated_packet.rtp_packet);
    return;
  }
  InsertVideoPacket(simulated_packet.rtp_packet);
}

void Receiver::InsertVideoPacket(const RtpPacketReceived& rtp_packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  RTC_DCHECK_EQ(rtp_packet.Ssrc(), ssrc_);
  adapter_.OnRtpPacket(rtp_packet);
}

void Receiver::InsertRtxPacket(const RtpPacketReceived& rtp_packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  RTC_DCHECK_EQ(rtp_packet.Ssrc(), rtx_ssrc_);
  rtx_receive_stream_.OnRtpPacket(rtp_packet);
}

}  // namespace webrtc::video_timing_simulator
