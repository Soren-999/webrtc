/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef VIDEO_VIDEO_TIMING_SIMULATOR_DECODABLE_FRAME_SIMULATOR_H_
#define VIDEO_VIDEO_TIMING_SIMULATOR_DECODABLE_FRAME_SIMULATOR_H_

#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/video/frame_buffer.h"
#include "video/timing/simulator/metadata_tracker.h"

namespace webrtc {

// TODO(brandtr): Improve docs.
// Takes a sequence of assembled frames and registers a sequence of decodable
// frames to `MetadataTracker`.
class DecodableFrameSimulator {
 public:
  DecodableFrameSimulator(Environment env, MetadataTracker& metadata_tracker);
  ~DecodableFrameSimulator();

  DecodableFrameSimulator(const DecodableFrameSimulator&) = delete;
  DecodableFrameSimulator& operator=(const DecodableFrameSimulator&) = delete;

  void InsertFrame(std::unique_ptr<EncodedFrame> assembled_frame);

 private:
  SequenceChecker sequence_checker_;

  FrameBuffer frame_buffer_ RTC_GUARDED_BY(sequence_checker_);
  MetadataTracker& metadata_tracker_;
};

}  // namespace webrtc

#endif  // VIDEO_VIDEO_TIMING_SIMULATOR_DECODABLE_FRAME_SIMULATOR_H_