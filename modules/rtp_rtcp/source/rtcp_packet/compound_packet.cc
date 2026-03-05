/*
 *  Copyright (c) 2016 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/rtp_rtcp/source/rtcp_packet/compound_packet.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>

#include "modules/rtp_rtcp/source/rtcp_packet.h"
#include "rtc_base/checks.h"

namespace webrtc {
namespace rtcp {

CompoundPacket::CompoundPacket() = default;

CompoundPacket::~CompoundPacket() = default;

void CompoundPacket::Append(std::unique_ptr<RtcpPacket> packet) {
  RTC_CHECK(packet);
  appended_packets_.push_back(std::move(packet));
}

bool CompoundPacket::WriteTo(std::span<uint8_t> packet) const {
  for (const auto& appended : appended_packets_) {
    size_t block_size = appended->BlockLength();
    if (!appended->WriteTo(packet.first(block_size)))
      return false;
    packet = packet.subspan(block_size);
  }
  RTC_DCHECK(packet.empty());
  return true;
}

bool CompoundPacket::WriteFragmented(std::span<uint8_t> packet,
                                     size_t& index,
                                     PacketReadyCallback callback) const {
  for (const auto& appended : appended_packets_) {
    if (!appended->WriteFragmented(packet, index, callback))
      return false;
  }
  return true;
}

size_t CompoundPacket::BlockLength() const {
  size_t block_length = 0;
  for (const auto& appended : appended_packets_) {
    block_length += appended->BlockLength();
  }
  return block_length;
}

}  // namespace rtcp
}  // namespace webrtc
