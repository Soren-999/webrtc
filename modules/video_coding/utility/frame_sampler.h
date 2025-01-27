/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_VIDEO_CODING_UTILITY_FRAME_SAMPLER_H_
#define MODULES_VIDEO_CODING_UTILITY_FRAME_SAMPLER_H_

#include <cstdint>
#include <optional>

#include "api/video/video_frame.h"

namespace webrtc {

class FrameSampler {
 public:
  explicit FrameSampler(uint32_t rtp_timestamp_delta);
  // Determine whether the frame should be sampled (e.g. based on RTP timestamp
  // delta)
  bool ShouldBeSampled(const VideoFrame& frame);

 private:
  std::optional<uint32_t> last_rtp_timestamp_sampled_;

  const uint32_t rtp_timestamp_delta_;
};

}  // namespace webrtc

#endif  // MODULES_VIDEO_CODING_UTILITY_FRAME_SAMPLER_H_
