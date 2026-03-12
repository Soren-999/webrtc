/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_coding/codecs/opus/e2e_latency_header.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "api/array_view.h"
#include "modules/rtp_rtcp/source/byte_io.h"

namespace webrtc {

namespace {
// Flags for the serialized type.
enum Flags : uint8_t {
  kCaptureTimestampPresent = 0x01,
  kReceiverDelayPresent = 0x02,
};
}  // namespace

size_t E2ELatencyHeader::AppendTo(std::vector<uint8_t>& buffer) const {
  size_t start_size = buffer.size();
  uint8_t flags = 0;
  if (capture_timestamp_ms) {
    flags |= kCaptureTimestampPresent;
  }
  if (receiver_delay_ms) {
    flags |= kReceiverDelayPresent;
  }

  // Data section
  buffer.push_back(flags);
  if (capture_timestamp_ms) {
    uint64_t ts = static_cast<uint64_t>(*capture_timestamp_ms);
    std::array<uint8_t, 8> bytes;
    ByteWriter<uint64_t>::WriteBigEndian(bytes.data(), ts);
    buffer.insert(buffer.end(), bytes.begin(), bytes.end());
  }
  if (receiver_delay_ms) {
    uint32_t delay = static_cast<uint32_t>(*receiver_delay_ms);
    std::array<uint8_t, 4> bytes;
    ByteWriter<uint32_t>::WriteBigEndian(bytes.data(), delay);
    buffer.insert(buffer.end(), bytes.begin(), bytes.end());
  }

  // Footer: [Length (1 byte)] [Magic (1 byte)]
  size_t added_bytes = buffer.size() - start_size;
  // Length excludes the Footer itself (2 bytes).
  // Max length is 255.
  if (added_bytes > 255) {
    // Should not happen with current fields (~13 bytes).
    buffer.resize(start_size);
    return 0;
  }

  uint8_t len = static_cast<uint8_t>(added_bytes);
  buffer.push_back(len);
  uint8_t magic = kMagicByte;
  buffer.push_back(magic);

  return buffer.size() - start_size;
}

std::optional<E2ELatencyHeader> E2ELatencyHeader::Parse(
    ArrayView<const uint8_t> packet) {
  if (packet.size() < 2) {
    return std::nullopt;
  }

  // Check Magic
  if (packet[packet.size() - 1] != kMagicByte) {
    return std::nullopt;
  }

  // Check Length
  size_t len = packet[packet.size() - 2];
  size_t footer_size = 2;
  size_t total_metadata_size = len + footer_size;

  if (packet.size() < total_metadata_size) {
    return std::nullopt;
  }

  size_t data_start_offset = packet.size() - total_metadata_size;
  // Parse Data
  auto data = packet.subspan(data_start_offset);
  uint8_t flags = data[0];
  size_t offset = 1;

  E2ELatencyHeader header;

  if (flags & kCaptureTimestampPresent) {
    if (offset + 8 > len)
      return std::nullopt;
    header.capture_timestamp_ms = static_cast<int64_t>(
        ByteReader<uint64_t>::ReadBigEndian(data.subspan(offset).data()));
    offset += 8;
  }

  if (flags & kReceiverDelayPresent) {
    if (offset + 4 > len)
      return std::nullopt;
    header.receiver_delay_ms = static_cast<int32_t>(
        ByteReader<uint32_t>::ReadBigEndian(data.subspan(offset).data()));
    offset += 4;
  }

  if (offset != len) {
    // Length mismatch (trailing garbage or future fields?)
    // Strict parsing: Fail.
    return std::nullopt;
  }

  return header;
}

std::optional<E2ELatencyHeader> E2ELatencyHeader::ParseAndStrip(
    std::vector<uint8_t>& buffer) {
  auto result = Parse(buffer);
  if (result) {
    // Strip it.
    // Calculate size again (robustness).
    // Parse verified size >= 2.
    size_t len = buffer[buffer.size() - 2];
    size_t to_remove = len + 2;
    buffer.resize(buffer.size() - to_remove);
  }
  return result;
}

}  // namespace webrtc
