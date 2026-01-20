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

#include "absl/algorithm/container.h"
#include "api/units/timestamp.h"

namespace webrtc::video_timing_simulator {

// "Curiously recurring template pattern" base class for the
// `{Decodability,Rendering}Simulator::Stream` classes. This base class provides
// value accessors that are shared between the two derived classes, using
// values from the derived classes themselves.
// See https://en.wikipedia.org/wiki/Curiously_recurring_template_pattern.

template <typename FrameT, typename StreamT>
struct StreamBase {
  // All data members are defined in the derived class.

  // Cast `this` to the derived class.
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
};

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_STREAM_BASE_H_
