/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_TIMING_SIMULATOR_FRAME_METRICS_H_
#define VIDEO_TIMING_SIMULATOR_FRAME_METRICS_H_

#include <optional>

#include "api/units/time_delta.h"

namespace webrtc::video_timing_simulator {

// CRTP base class for providing metrics based on the values stored in
// `DecodabilitySimulator::Frame` and `RenderingSimulator::Frame`.
// See https://en.wikipedia.org/wiki/Curiously_recurring_template_pattern.

template <typename FrameT>
struct FrameMetricsBase {
  // Safely cast `this` to the derived class.
  const FrameT* self() const { return static_cast<const FrameT*>(this); }

  // -- Comparators --
  static bool AssembledOrder(const FrameT& a, const FrameT& b) {
    return a.assembled_timestamp < b.assembled_timestamp;
  }

  // --- Metrics ---

  // Difference in packet counts between subsequent frames.
  std::optional<int> InterPacketCount(const FrameT& prev) const {
    if (self()->num_packets <= 0 || prev.num_packets <= 0) {
      return std::nullopt;
    }
    return self()->num_packets - prev.num_packets;
  }

  // Difference in frame size (bytes) between subsequent frames.
  std::optional<int64_t> InterFrameSizeBytes(const FrameT& prev) const {
    if (self()->size.IsZero() || prev.size.IsZero()) {
      return std::nullopt;
    }
    return self()->size.bytes() - prev.size.bytes();
  }

  // Difference in departure time (ms) between subsequent frames.
  TimeDelta InterDepartureTime(const FrameT& prev) const {
    if (self()->unwrapped_rtp_timestamp < 0 ||
        prev.unwrapped_rtp_timestamp < 0) {
      return TimeDelta::PlusInfinity();
    }
    constexpr int64_t kRtpTicksPerMs = 90;
    int64_t inter_departure_time_ms =
        (self()->unwrapped_rtp_timestamp - prev.unwrapped_rtp_timestamp) /
        kRtpTicksPerMs;
    return TimeDelta::Millis(inter_departure_time_ms);
  }

  // Difference in assembly time (ms) between subsequent frames.
  TimeDelta InterAssemblyTime(const FrameT& prev) const {
    return self()->assembled_timestamp - prev.assembled_timestamp;
  }
};

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_FRAME_METRICS_H_
