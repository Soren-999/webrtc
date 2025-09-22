/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "video/timing/simulator/decodable_frame_simulator.h"

#include <utility>

#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "rtc_base/logging.h"

namespace webrtc {

DecodableFrameSimulator::DecodableFrameSimulator(
    Environment env,
    uint32_t ssrc,
    Config config,
    DecodableFrameEvents* absl_nonnull observer)
    : env_(env),
      config_(config),
      ssrc_(ssrc),
      frame_buffer_(config.max_frame_buffer_size,
                    config.max_frame_buffer_history,
                    env.field_trials()),
      observer_(*observer) {}

DecodableFrameSimulator::~DecodableFrameSimulator() = default;

void DecodableFrameSimulator::SetDecodedCb(
    absl::AnyInvocable<void(int64_t) const> decoded_cb) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  decoded_cb_ = std::move(decoded_cb);
}

void DecodableFrameSimulator::InsertFrame(
    std::unique_ptr<EncodedFrame> assembled_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  RTC_CHECK(decoded_cb_) << "Callback must be set before running";
  if (!frame_buffer_.InsertFrame(std::move(assembled_frame))) {
    RTC_LOG(LS_ERROR) << "FrameBuffer insertion error";
  }

  // TODO(brandtr): Expand the logging of thestate evolution here.
  // For example, we should split updates to the input state (frame continuity)
  // from output state (decodability).
  while (frame_buffer_.DecodableTemporalUnitsInfo()) {
    absl::InlinedVector<std::unique_ptr<webrtc::EncodedFrame>, 4>
        next_decodable_frames =
            frame_buffer_.ExtractNextDecodableTemporalUnit();
    for (auto& encoded_frame : next_decodable_frames) {
      RTC_LOG(LS_VERBOSE) << "Decodable frame: ssrc=" << ssrc_
                          << ", frame_id=" << encoded_frame->Id()
                          << ", keyframe=" << encoded_frame->is_keyframe()
                          << ", @" << env_.clock().TimeInMilliseconds();
      observer_.OnDecodableFrame(*encoded_frame);
      decoded_cb_(encoded_frame->Id());
      encoded_frame.reset();
    }
  }
}

}  // namespace webrtc
