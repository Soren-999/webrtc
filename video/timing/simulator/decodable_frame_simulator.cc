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
#include "video/timing/simulator/metadata_tracker.h"

namespace webrtc {

// TODO(brandtr): Tune these.
constexpr int kMaxFrameBufferSize = 100;
constexpr int kMaxFrameBufferHistory = 100;

DecodableFrameSimulator::DecodableFrameSimulator(
    Environment env,
    MetadataTracker* metadata_tracker)
    : frame_buffer_(kMaxFrameBufferSize,
                    kMaxFrameBufferHistory,
                    env.field_trials()),
      metadata_tracker_(*metadata_tracker) {}

DecodableFrameSimulator::~DecodableFrameSimulator() = default;

void DecodableFrameSimulator::SetDecodedCb(
    absl::AnyInvocable<void(int64_t) const> decoded_cb) {
  decoded_cb_ = std::move(decoded_cb);
}

void DecodableFrameSimulator::InsertFrame(
    std::unique_ptr<EncodedFrame> assembled_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  RTC_CHECK(decoded_cb_) << "Must set callback";
  if (!frame_buffer_.InsertFrame(std::move(assembled_frame))) {
    RTC_LOG(LS_ERROR) << "FrameBuffer insertion error";
  }

  // TODO(brandtr): Improve this!
  while (frame_buffer_.DecodableTemporalUnitsInfo().has_value()) {
    absl::InlinedVector<std::unique_ptr<webrtc::EncodedFrame>, 4>
        next_decodable_frames =
            frame_buffer_.ExtractNextDecodableTemporalUnit();
    for (const auto& encoded_frame : next_decodable_frames) {
      metadata_tracker_.OnDecodableFrame(*encoded_frame);
      // Fake decode.
      decoded_cb_(encoded_frame->Id());
    }
  }
}

}  // namespace webrtc
