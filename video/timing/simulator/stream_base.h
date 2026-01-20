/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_TIMING_SIMULATOR_STREAM_BASE_H_
#define VIDEO_TIMING_SIMULATOR_STREAM_BASE_H_

#include <cstddef>

#include "absl/algorithm/container.h"
#include "api/array_view.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/logging.h"
#include "rtc_base/numerics/moving_percentile_filter.h"

namespace webrtc::video_timing_simulator {

// "Curiously recurring template pattern" base class for the
// `{Decodability,Rendering}Simulator::Stream` classes. This base class provides
// value accessors that are shared between the two derived classes, using
// values from the derived classes themselves.
// See https://en.wikipedia.org/wiki/Curiously_recurring_template_pattern.

template <typename FrameT, typename StreamT>
struct StreamBase {
  // All data members are defined in the derived class.

  // Cast `this` to the derived class. Used to access data members.
  StreamT* self() { return static_cast<StreamT*>(this); }  // For sorting.
  const StreamT* self() const { return static_cast<const StreamT*>(this); }

  // -- Helpers --
  bool IsEmpty() const { return self()->frames.empty(); }
  bool operator<(const StreamT& other) const {
    Timestamp creation_timestamp = self()->creation_timestamp;
    if (creation_timestamp != other.creation_timestamp) {
      return creation_timestamp < other.creation_timestamp;
    }
    return self()->ssrc < other.ssrc;
  }

  // -- Sorting --
  void SortFramesInDepartureOrder() {
    absl::c_sort(self()->frames, FrameT::DepartureOrder);
  }
  void SortFramesInArrivalOrder() {
    absl::c_sort(self()->frames, FrameT::ArrivalOrder);
  }
  void SortFramesInAssembledOrder() {
    absl::c_sort(self()->frames, FrameT::AssembledOrder);
  }

  // -- Metric population --
  void PopulateFrameDelayVariations(float baseline_percentile = 0.0,
                                    size_t baseline_window_size = 300) {
    ArrayView<FrameT> frames = self()->frames;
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
};

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_STREAM_BASE_H_
