/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_TIMING_SIMULATOR_FRAME_BASE_H_
#define VIDEO_TIMING_SIMULATOR_FRAME_BASE_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/logging.h"
#include "rtc_base/numerics/moving_percentile_filter.h"

namespace webrtc::video_timing_simulator {

// "Curiously recurring template pattern" base class for the
// `{Decodability,Rendering}Simulator::Frame` classes. This base class provides
// value accessors that are shared between the two derived classes, using
// values from the derived classes themselves.
// See https://en.wikipedia.org/wiki/Curiously_recurring_template_pattern.
template <typename FrameT>
struct FrameBase {
  // All data members are defined in the derived class.

  // Cast `this` to the derived class.
  const FrameT* self() const { return static_cast<const FrameT*>(this); }

  // -- Comparators --
  static bool DepartureOrder(const FrameT& a, const FrameT& b) {
    return a.DepartureTimestamp() < b.DepartureTimestamp();
  }
  static bool ArrivalOrder(const FrameT& a, const FrameT& b) {
    return a.ArrivalTimestamp() < b.ArrivalTimestamp();
  }
  static bool AssembledOrder(const FrameT& a, const FrameT& b) {
    return a.assembled_timestamp < b.assembled_timestamp;
  }
  bool operator<(const FrameT& other) const {
    return ArrivalOrder(*self(), other);
  }

  // -- Value accessors --
  // Departure time, as determined by (possibly normalized) RTP timestamp from
  // the derived class.
  Timestamp DepartureTimestamp(
      Timestamp normalization_offset = Timestamp::Zero()) const {
    int64_t unwrapped_rtp_timestamp = self()->unwrapped_rtp_timestamp;
    if (unwrapped_rtp_timestamp < 0) {
      return Timestamp::PlusInfinity();
    }
    constexpr int64_t kMicrosPerMillis = 1'000;
    constexpr int64_t kRtpVideoTicksPerMillis = 90;
    int64_t departure_timestamp_us =
        (unwrapped_rtp_timestamp * kMicrosPerMillis) / kRtpVideoTicksPerMillis;
    return Timestamp::Micros(departure_timestamp_us -
                             normalization_offset.us());
  }
  // Normalized arrival time.
  Timestamp ArrivalTimestamp(Timestamp normalization_offset) const {
    int64_t arrival_timestamp_us = self()->ArrivalTimestamp().us();
    return Timestamp::Micros(arrival_timestamp_us - normalization_offset.us());
  }
  // One way delay with required timestamp offset normalization.
  TimeDelta OneWayDelay(Timestamp arrival_offset,
                        Timestamp departure_offset) const {
    return ArrivalTimestamp(arrival_offset) -
           DepartureTimestamp(departure_offset);
  }
};

// -- Metric population --
template <typename FrameT>
void PopulateFrameDelayVariations(std::vector<FrameT>& frames,
                                  float baseline_percentile = 0.0,
                                  size_t baseline_window_size = 300) {
  if (frames.empty()) {
    return;
  }

  // Set up baseline.
  // TODO: b/423646186 - Consider improving this baseline selection.
  Timestamp first_arrival_timestamp = frames[0].ArrivalTimestamp();
  if (!first_arrival_timestamp.IsFinite()) {
    RTC_LOG(LS_WARNING) << "No first arrival time, giving up";
    return;
  }
  Timestamp first_departure_timestamp = frames[0].DepartureTimestamp();
  if (!first_departure_timestamp.IsFinite()) {
    RTC_LOG(LS_WARNING) << "No first departure time, giving up";
    return;
  }
  MovingPercentileFilter<TimeDelta> baseline_filter(baseline_percentile,
                                                    baseline_window_size);

  // Calculate.
  for (auto& frame : frames) {
    TimeDelta one_way_delay =
        frame.OneWayDelay(first_arrival_timestamp, first_departure_timestamp);
    baseline_filter.Insert(one_way_delay);
    frame.frame_delay_variation =
        one_way_delay - baseline_filter.GetFilteredValue();
  }
}

// --- Inter-frame metrics ---
// Difference in packet counts between two frames.
template <typename T>
std::optional<int> InterPacketCount(const T& cur, const T& prev) {
  if (cur.num_packets <= 0 || prev.num_packets <= 0) {
    return std::nullopt;
  }
  return cur.num_packets - prev.num_packets;
}
// Difference in frame size (bytes) between two frames.
template <typename T>
std::optional<int64_t> InterFrameSizeBytes(const T& cur, const T& prev) {
  if (cur.size.IsZero() || prev.size.IsZero()) {
    return std::nullopt;
  }
  return cur.size.bytes() - prev.size.bytes();
}
// Difference in departure timestamp between two frames.
template <typename T>
TimeDelta InterDepartureTime(const T& cur, const T& prev) {
  return cur.DepartureTimestamp() - prev.DepartureTimestamp();
}
// Difference in arrival timestamp between two frames.
template <typename T>
TimeDelta InterArrivalTime(const T& cur, const T& prev) {
  return cur.ArrivalTimestamp() - prev.ArrivalTimestamp();
}
// https://datatracker.ietf.org/doc/html/rfc5481#section-1
template <typename T>
TimeDelta InterFrameDelayVariation(const T& cur, const T& prev) {
  return InterArrivalTime(cur, prev) - InterDepartureTime(cur, prev);
}
// Difference in assembled timestamp between two frames.
template <typename T>
TimeDelta InterAssemblyTime(const T& cur, const T& prev) {
  return cur.assembled_timestamp - prev.assembled_timestamp;
}

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_FRAME_BASE_H_
