/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef VIDEO_TIMING_SIMULATOR_DECODABLE_FRAME_SIMULATOR_H_
#define VIDEO_TIMING_SIMULATOR_DECODABLE_FRAME_SIMULATOR_H_

#include <cstdint>
#include <memory>

#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/video/frame_buffer.h"

namespace webrtc {

class DecodableFrameEvents {
 public:
  virtual ~DecodableFrameEvents() = default;
  virtual void OnDecodableFrame(const EncodedFrame& frame) = 0;
};

// The `DecodableFrameSimulator` takes a sequence of assembled `EncodedFrame`s
// (belonging to the same SSRC), and produces a sequence of decodable
// `EncodedFrame`s. This is done by directly calling the `FrameBuffer` and
// immediately outputting any decodable frame. That is, no dejittering is
// performed.
//
// The outputs of this class are interesting for knowing the earliest possible
// time that an assembed frame was decodable.
class DecodableFrameSimulator {
 public:
  struct Config {
    // TODO(brandtr): Tune these.
    int max_frame_buffer_size = 800;
    int max_frame_buffer_history = 1 << 13;
  };

  DecodableFrameSimulator(Environment env,
                          uint32_t ssrc,
                          Config config,
                          DecodableFrameEvents* absl_nonnull observer);
  ~DecodableFrameSimulator();

  DecodableFrameSimulator(const DecodableFrameSimulator&) = delete;
  DecodableFrameSimulator& operator=(const DecodableFrameSimulator&) = delete;

  // Sets the decode callback, post construction.
  void SetDecodedCb(absl::AnyInvocable<void(int64_t) const> decoded_cb);

  // Inserts `assembled_frame` into the `FrameBuffer`, and will log any
  // decodable frames to the `observer`.
  void InsertFrame(std::unique_ptr<EncodedFrame> assembled_frame);

 private:
  // Environment.
  SequenceChecker sequence_checker_;
  Environment env_;
  const Config config_;
  const uint32_t ssrc_;

  // Worker object.
  FrameBuffer frame_buffer_ RTC_GUARDED_BY(sequence_checker_);

  // Outputs.
  DecodableFrameEvents& observer_;
  absl::AnyInvocable<void(int64_t) const> decoded_cb_
      RTC_GUARDED_BY(sequence_checker_);
};

}  // namespace webrtc

#endif  // VIDEO_TIMING_SIMULATOR_DECODABLE_FRAME_SIMULATOR_H_
