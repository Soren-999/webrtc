/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_VIDEO_TIMING_VIDEO_JITTER_TIMING_INTERFACE_H_
#define API_VIDEO_TIMING_VIDEO_JITTER_TIMING_INTERFACE_H_

#include <cstdint>
#include <optional>

#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"

namespace webrtc {

// NOTE: This class is still under development and may change without notice.
class VideoJitterTimingInterface {
 public:
  virtual ~VideoJitterTimingInterface() = default;

  virtual void Reset() = 0;

  virtual void OnCompleteFrame(uint32_t rtp_timestamp,
                               Timestamp receive_time) = 0;

  virtual std::optional<Timestamp> ExtrapolateLocalTime(
      uint32_t rtp_timestamp) const = 0;

  virtual std::optional<TimeDelta> OnDecodableTemporalUnit(
      uint32_t rtp_timestamp,
      DataSize superframe_size,
      Timestamp max_receive_time,
      bool was_retransmitted) = 0;

  virtual void UpdateRtt(TimeDelta rtt) = 0;
};

}  // namespace webrtc

#endif  // API_VIDEO_TIMING_VIDEO_JITTER_TIMING_INTERFACE_H_
