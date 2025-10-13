/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/utils.h"

#include <algorithm>

#include "api/units/timestamp.h"
#include "api/video/encoded_frame.h"

namespace webrtc::video_timing_simulator {

FrameArrivalTimestamps GetFrameArrivalTimestamps(const EncodedFrame& frame) {
  FrameArrivalTimestamps frame_arrival;
  for (const auto& packet_info : frame.PacketInfos()) {
    const Timestamp& receive_time = packet_info.receive_time();
    if (receive_time.IsFinite()) {
      frame_arrival.first_packet =
          std::min(frame_arrival.first_packet, receive_time);
      frame_arrival.last_packet =
          std::max(frame_arrival.last_packet, receive_time);
    }
  }
  return frame_arrival;
}

}  // namespace webrtc::video_timing_simulator
