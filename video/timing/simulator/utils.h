/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_TIMING_SIMULATOR_UTILS_H_
#define VIDEO_TIMING_SIMULATOR_UTILS_H_

#include "api/units/timestamp.h"
#include "api/video/encoded_frame.h"

namespace webrtc::video_timing_simulator {

struct FrameArrivalTimestamps {
  Timestamp first_packet = Timestamp::PlusInfinity();
  Timestamp last_packet = Timestamp::MinusInfinity();
};

FrameArrivalTimestamps GetFrameArrivalTimestamps(const EncodedFrame& frame);

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_UTILS_H_
