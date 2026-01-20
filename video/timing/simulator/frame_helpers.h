/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_TIMING_SIMULATOR_FRAME_HELPERS_H_
#define VIDEO_TIMING_SIMULATOR_FRAME_HELPERS_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "absl/algorithm/container.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/logging.h"
#include "rtc_base/numerics/moving_percentile_filter.h"

// Helper functions for calculating values and metrics for frames.
// Implemented as templated free functions to support both frame classes.

namespace webrtc::video_timing_simulator {

// -- Value accessors --
// Departure time (possibly offset), as determined by RTP timestamp from
// the derived class.
template <typename FrameT>
Timestamp DepartureTimestamp(const FrameT& frame,
                             Timestamp offset = Timestamp::Zero()) {
  int64_t unwrapped_rtp_timestamp = frame.unwrapped_rtp_timestamp;
  if (unwrapped_rtp_timestamp < 0) {
    return Timestamp::PlusInfinity();
  }
  constexpr int64_t kMicrosPerMillis = 1'000;
  constexpr int64_t kRtpVideoTicksPerMillis = 90;
  int64_t numerator =
      (unwrapped_rtp_timestamp * kMicrosPerMillis + /*90/2=*/45);
  int64_t departure_timestamp_us = numerator / kRtpVideoTicksPerMillis;
  return Timestamp::Micros(departure_timestamp_us - offset.us());
}

// Arrival time (possibly offset), as determined by `ArrivalTimestamp()` from
// the derived class. This allows derived classes to define themselves the
// meaning of "arrival": typically decodable or rendered, but could be assembled
// or decoded as well.
template <typename FrameT>
Timestamp ArrivalTimestamp(const FrameT& frame,
                           Timestamp offset = Timestamp::Zero()) {
  return Timestamp::Micros(frame.ArrivalTimestamp().us() - offset.us());
}

// -- Comparators and sorting --
template <typename FrameT>
bool DepartureOrder(const FrameT& a, const FrameT& b) {
  return DepartureTimestamp(a) < DepartureTimestamp(b);
}
template <typename FrameT>
void SortFramesInDepartureOrder(std::vector<FrameT>& frames) {
  absl::c_sort(frames, DepartureOrder<FrameT>);
}

template <typename FrameT>
bool ArrivalOrder(const FrameT& a, const FrameT& b) {
  return ArrivalTimestamp(a) < ArrivalTimestamp(b);
}
template <typename FrameT>
void SortFramesInArrivalOrder(std::vector<FrameT>& frames) {
  absl::c_sort(frames, ArrivalOrder<FrameT>);
}

// -- Per-frame metrics --
// One way delay with required timestamp offset normalization.
template <typename FrameT>
TimeDelta OneWayDelay(const FrameT& frame,
                      Timestamp arrival_offset,
                      Timestamp departure_offset) {
  return ArrivalTimestamp(frame, arrival_offset) -
         DepartureTimestamp(frame, departure_offset);
}

// -- Metric population --
template <typename FrameT>
void PopulateFrameDelayVariations(std::vector<FrameT>& frames,
                                  float baseline_percentile = 0.0,
                                  size_t baseline_window_size = 300) {
  if (frames.empty()) {
    return;
  }

  // Baseline filter.
  Timestamp first_arrival_timestamp = ArrivalTimestamp(frames[0]);
  if (!first_arrival_timestamp.IsFinite()) {
    // TODO: b/423646186 - Consider improving the offset selection.
    RTC_LOG(LS_WARNING) << "No first arrival time, giving up";
    return;
  }
  Timestamp first_departure_timestamp = DepartureTimestamp(frames[0]);
  if (!first_departure_timestamp.IsFinite()) {
    // TODO: b/423646186 - Consider improving the offset selection.
    RTC_LOG(LS_WARNING) << "No first departure time, giving up";
    return;
  }
  MovingPercentileFilter<TimeDelta> baseline_filter(baseline_percentile,
                                                    baseline_window_size);

  // Calculate frame delay variations relative the moving baseline.
  for (auto& frame : frames) {
    TimeDelta one_way_delay =
        OneWayDelay(frame, first_arrival_timestamp, first_departure_timestamp);
    baseline_filter.Insert(one_way_delay);
    frame.frame_delay_variation =
        one_way_delay - baseline_filter.GetFilteredValue();
  }
}

// --- Inter-frame metrics ---
// Difference in packet counts between two frames.
template <typename FrameT>
std::optional<int> InterPacketCount(const FrameT& cur, const FrameT& prev) {
  if (cur.num_packets <= 0 || prev.num_packets <= 0) {
    return std::nullopt;
  }
  return cur.num_packets - prev.num_packets;
}

// Difference in frame size (bytes) between two frames.
template <typename FrameT>
std::optional<int64_t> InterFrameSizeBytes(const FrameT& cur,
                                           const FrameT& prev) {
  if (cur.size.IsZero() || prev.size.IsZero()) {
    return std::nullopt;
  }
  return cur.size.bytes() - prev.size.bytes();
}

// Difference in departure timestamp between two frames.
template <typename FrameT>
TimeDelta InterDepartureTime(const FrameT& cur, const FrameT& prev) {
  return DepartureTimestamp(cur) - DepartureTimestamp(prev);
}

// Difference in arrival timestamp between two frames.
template <typename FrameT>
TimeDelta InterArrivalTime(const FrameT& cur, const FrameT& prev) {
  return ArrivalTimestamp(cur) - ArrivalTimestamp(prev);
}

// https://datatracker.ietf.org/doc/html/rfc5481#section-1
template <typename FrameT>
TimeDelta InterFrameDelayVariation(const FrameT& cur, const FrameT& prev) {
  return InterArrivalTime(cur, prev) - InterDepartureTime(cur, prev);
}

// Difference in assembled timestamp between two frames.
template <typename FrameT>
TimeDelta InterAssembledTime(const FrameT& cur, const FrameT& prev) {
  return cur.assembled_timestamp - prev.assembled_timestamp;
}

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_FRAME_HELPERS_H_
