/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/rtp_rtcp/source/rtp_depacketizer_sframe.h"

#include <bitset>
#include <memory>
#include <utility>

#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "modules/rtp_rtcp/source/sframe_descriptor.h"
#include "modules/rtp_rtcp/source/sframe_rtp_packet_received.h"

namespace webrtc {

std::unique_ptr<SframeRtpPacketReceived> CreateSframeFromRtpPacketReceived(
    const RtpPacketReceived& packet) {
  if (packet.payload_size() < SFrameDescriptor::kSize) {
    return nullptr;
  }

  const std::bitset<8> bits(packet.payload()[0]);
  SFrameDescriptor descriptor;
  descriptor.start = bits[SFrameDescriptor::kSBit];
  descriptor.end = bits[SFrameDescriptor::kEBit];
  descriptor.encryption_level = bits[SFrameDescriptor::kTBit]
                                    ? SframeEncryptionLevel::kPacket
                                    : SframeEncryptionLevel::kFrame;

  auto stripped = std::make_unique<RtpPacketReceived>(packet);
  stripped->SetPayload(packet.payload().subspan(SFrameDescriptor::kSize));
  return std::make_unique<SframeRtpPacketReceived>(std::move(stripped),
                                                   descriptor);
}

}  // namespace webrtc
