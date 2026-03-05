/*
 *  Copyright (c) 2014 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/rtp_rtcp/source/rtcp_packet.h"

#include <cstddef>
#include <cstdint>
#include <span>

#include "modules/rtp_rtcp/include/rtp_rtcp_defines.h"
#include "rtc_base/buffer.h"
#include "rtc_base/checks.h"

namespace webrtc {
namespace rtcp {

Buffer RtcpPacket::Build() const {
  size_t size = BlockLength();
  Buffer packet = Buffer::CreateWithCapacity(size);

  packet.AppendData(size, [&](std::span<uint8_t> data) {
    bool created = WriteTo(data);
    RTC_DCHECK(created) << "Invalid packet is not supported.";
    return data.size();
  });
  return packet;
}

bool RtcpPacket::WriteFragmented(std::span<uint8_t> buffer,
                                 size_t& position,
                                 PacketReadyCallback callback) const {
  RTC_DCHECK_LE(position, buffer.size());
  RTC_DCHECK(callback);

  size_t block_size = BlockLength();
  if (block_size > buffer.size()) {
    // Not enough space for the full packet, and this packet doesn't support
    // fragmented write.
    return false;
  }

  if (block_size > buffer.size() - position) {
    // Enough space to fit this packet into full buffer, but not enough to
    // fit into remaining buffer - free up the buffer.
    callback(buffer.first(position));
    position = 0;
  }

  if (!WriteTo(buffer.subspan(position, block_size))) {
    return false;
  }
  position += block_size;
  return true;
}

bool RtcpPacket::Build(size_t max_length, PacketReadyCallback callback) const {
  RTC_CHECK(callback);
  uint8_t buffer[IP_PACKET_SIZE];
  size_t index = 0;
  if (!WriteFragmented(std::span(buffer).first(max_length), index, callback))
    return false;
  if (index > 0) {
    callback(std::span(buffer).first(index));
  }
  return true;
}

// From RFC 3550, RTP: A Transport Protocol for Real-Time Applications.
//
// RTP header format.
//   0                   1                   2                   3
//   0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
//  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
//  |V=2|P| RC/FMT  |      PT       |             length            |
//  +-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+-+
void RtcpPacket::WriteHeader(std::span<uint8_t> buffer,
                             uint8_t count_or_format,
                             uint8_t packet_type,
                             bool padding) {
  RTC_DCHECK_GE(buffer.size(), kHeaderLength);
  RTC_DCHECK_EQ(buffer.size() % 4, 0);
  size_t payload_size_32bit_words = (buffer.size() - kHeaderLength) / 4;
  RTC_DCHECK_LE(payload_size_32bit_words, 0xffff);
  RTC_DCHECK_LE(count_or_format, 0x1f);
  constexpr uint8_t kVersionBits = 2 << 6;
  buffer[0] = kVersionBits | static_cast<uint8_t>(count_or_format);
  if (padding) {
    buffer[0] |= 1 << 5;
  }
  buffer[1] = packet_type;
  buffer[2] = (payload_size_32bit_words >> 8) & 0xff;
  buffer[3] = payload_size_32bit_words & 0xff;
}

}  // namespace rtcp
}  // namespace webrtc
