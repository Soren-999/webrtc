/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/video_coding/utility/frame_sampler.h"

#include <cstdint>

namespace webrtc {

FrameSampler::FrameSampler(uint32_t rtp_timestamp_delta)
    : rtp_timestamp_delta_(rtp_timestamp_delta) {}

bool FrameSampler::ShouldBeSampled(uint32_t rtp_timestamp) {
  if (!last_rtp_timestamp_sampled_.has_value() ||
      (rtp_timestamp - *last_rtp_timestamp_sampled_ >= rtp_timestamp_delta_)) {
    last_rtp_timestamp_sampled_ = rtp_timestamp;
    return true;
  }
  return false;
}
}  // namespace webrtc
