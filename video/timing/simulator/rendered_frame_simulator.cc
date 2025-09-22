/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/rendered_frame_simulator.h"

#include <optional>
#include <utility>

#include "api/environment/environment.h"
#include "api/task_queue/task_queue_base.h"
#include "api/video/i420_buffer.h"
#include "rtc_base/logging.h"
#include "video/render/incoming_video_stream.h"
#include "video/task_queue_frame_decode_scheduler.h"

namespace webrtc {

RenderedFrameSimulator::RenderedFrameSimulator(
    Environment env,
    uint32_t ssrc,
    Config config,
    std::unique_ptr<VCMTiming> video_timing,
    RenderedFrameEvents* absl_nonnull observer)
    : env_(env),
      ssrc_(ssrc),
      config_(config),
      video_timing_(std::move(video_timing)),
      video_stream_buffer_controller_(
          &env.clock(),
          TaskQueueBase::Current(),
          video_timing_.get(),
          /*stats_proxy=*/this,
          /*receiver=*/this,
          config.max_wait_for_keyframe,
          config.max_wait_for_frame,
          std::make_unique<TaskQueueFrameDecodeScheduler>(
              &env_.clock(),
              TaskQueueBase::Current()),
          env_.field_trials()),
      video_frame_buffer_(I420Buffer::Create(/*width=*/1, /*height=*/1)),
      incoming_video_stream_(
          std::make_unique<IncomingVideoStream>(env_,
                                                config_.render_delay.ms(),
                                                /*callback=*/this)),
      observer_(*observer) {
  video_stream_buffer_controller_.StartNextDecode(/*keyframe_required=*/true);
}

RenderedFrameSimulator::~RenderedFrameSimulator() {
  video_stream_buffer_controller_.Stop();
}

void RenderedFrameSimulator::SetDecodedCb(
    absl::AnyInvocable<void(int64_t) const> decoded_cb) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  decoded_cb_ = std::move(decoded_cb);
}

void RenderedFrameSimulator::InsertFrame(
    std::unique_ptr<EncodedFrame> encoded_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  std::optional<int64_t> last_continuous_frame_id =
      video_stream_buffer_controller_.InsertFrame(std::move(encoded_frame));
  if (last_continuous_frame_id) {
    RTC_LOG(LS_VERBOSE) << "Continuous frame: ssrc=" << ssrc_
                        << ", frame_id=" << *last_continuous_frame_id << ", @"
                        << env_.clock().TimeInMilliseconds();
  }
}

void RenderedFrameSimulator::OnEncodedFrame(
    std::unique_ptr<EncodedFrame> encoded_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);

  // TODO(brandtr): Improve this simulate decode. Add some decode time (1-2ms),
  // and update VideoTiming accordingly.
  VideoFrame decoded_frame = SimulateDecode(*encoded_frame);

  RTC_LOG(LS_VERBOSE) << "Decoded frame: ssrc=" << ssrc_
                      << ", frame_id=" << encoded_frame->Id()
                      << ", keyframe=" << encoded_frame->is_keyframe() << ", @"
                      << env_.clock().TimeInMilliseconds();
  observer_.OnDecodedFrame(*encoded_frame);
  decoded_cb_(encoded_frame->Id());
  encoded_frame.reset();

  incoming_video_stream_->OnFrame(decoded_frame);

  video_stream_buffer_controller_.StartNextDecode(
      /*keyframe_required=*/false);
}

void RenderedFrameSimulator::OnDecodableFrameTimeout(TimeDelta wait_time) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);

  RTC_LOG(LS_VERBOSE) << "Decodable timeout: ssrc=" << ssrc_
                      << ", wait_ms=" << wait_time.ms()
                      << ", ts_ms=" << env_.clock().TimeInMilliseconds();

  // observer_.OnDecodableFrameTimeout(wait_time);
  video_stream_buffer_controller_.StartNextDecode(/*keyframe_required=*/true);
}

void RenderedFrameSimulator::OnFrame(const VideoFrame& decoded_frame) {
  RTC_LOG(LS_VERBOSE) << "Rendered frame: ssrc=" << ssrc_
                      << ", frame_id=" << decoded_frame.id() << ", @"
                      << env_.clock().TimeInMilliseconds();
  observer_.OnRenderedFrame(decoded_frame);
}

VideoFrame RenderedFrameSimulator::SimulateDecode(
    const EncodedFrame& encoded_frame) const {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  return VideoFrame::Builder()
      .set_video_frame_buffer(video_frame_buffer_)
      .set_timestamp_us(encoded_frame.RenderTimestamp()->us())
      .set_timestamp_rtp(encoded_frame.RtpTimestamp())
      .set_id(encoded_frame.Id())
      .build();
}

// TODO(brandtr): Implement.
void RenderedFrameSimulator::OnCompleteFrame(bool is_keyframe,
                                             size_t size_bytes,
                                             VideoContentType content_type) {}

void RenderedFrameSimulator::OnDroppedFrames(uint32_t frames_dropped) {}

void RenderedFrameSimulator::OnDecodableFrame(TimeDelta jitter_buffer_delay,
                                              TimeDelta target_delay,
                                              TimeDelta minimum_delay) {}

void RenderedFrameSimulator::OnFrameBufferTimingsUpdated(
    int estimated_max_decode_time_ms,
    int current_delay_ms,
    int target_delay_ms,
    int jitter_delay_ms,
    int min_playout_delay_ms,
    int render_delay_ms) {}

void RenderedFrameSimulator::OnTimingFrameInfoUpdated(
    const TimingFrameInfo& info) {}

}  // namespace webrtc
