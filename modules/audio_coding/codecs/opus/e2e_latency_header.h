/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_AUDIO_CODING_CODECS_OPUS_E2E_LATENCY_HEADER_H_
#define MODULES_AUDIO_CODING_CODECS_OPUS_E2E_LATENCY_HEADER_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "api/array_view.h"

namespace webrtc {

// Metadata header for End-to-End Latency measurement.
// usage:
//   E2ELatencyHeader header;
//   header.capture_timestamp_ms = ...;
//   header.receiver_delay_ms = ...;
//   header.AppendTo(buffer);
//
//   auto head = E2ELatencyHeader::ParseAndStrip(buffer);
struct E2ELatencyHeader {
  static constexpr uint8_t kMagicByte = 0xD0;

  // Timestamps are in milliseconds (ntp_time_ms).
  std::optional<int64_t> capture_timestamp_ms;
  std::optional<int32_t> receiver_delay_ms;

  // Appends this header to the end of the buffer.
  // Returns number of bytes appended.
  size_t AppendTo(std::vector<uint8_t>& buffer) const;

  // Checks if the buffer ends with a valid E2E Latency Header.
  // If valid, returns the header and *removes* it from the buffer.
  // If invalid, returns nullopt and leaves buffer unchanged.
  static std::optional<E2ELatencyHeader> ParseAndStrip(
      std::vector<uint8_t>& buffer);

  // Non-destructive parse.
  static std::optional<E2ELatencyHeader> Parse(ArrayView<const uint8_t> packet);
};

}  // namespace webrtc

#endif  // MODULES_AUDIO_CODING_CODECS_OPUS_E2E_LATENCY_HEADER_H_
