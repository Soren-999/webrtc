/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/rendering_tracker.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include "absl/base/nullability.h"
#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_base.h"
#include "api/units/time_delta.h"
#include "api/video/encoded_frame.h"
#include "api/video/i420_buffer.h"
#include "api/video/video_frame.h"
#include "modules/video_coding/timing/timing.h"
#include "rtc_base/logging.h"
#include "video/render/incoming_video_stream.h"
#include "video/task_queue_frame_decode_scheduler.h"
#include "video/timing/simulator/assembler.h"

namespace webrtc::video_frame_simulator {

RenderingTracker::RenderingTracker(Environment env,
                                   Config config,
                                   std::unique_ptr<VCMTiming> video_timing,
                                   RenderingTrackerEvents* absl_nonnull
                                       observer)
    : env_(env),
      simulator_queue_(TaskQueueBase::Current()),
      config_(config),
      video_timing_(std::move(video_timing)),
      video_stream_buffer_controller_(
          &env.clock(),
          simulator_queue_,
          video_timing_.get(),
          /*stats_proxy=*/this,
          /*receiver=*/this,
          config.max_wait_for_keyframe,
          config.max_wait_for_frame,
          std::make_unique<TaskQueueFrameDecodeScheduler>(&env_.clock(),
                                                          simulator_queue_),
          env_.field_trials()),
      video_frame_buffer_(I420Buffer::Create(/*width=*/1, /*height=*/1)),
      incoming_video_stream_(
          std::make_unique<IncomingVideoStream>(env_,
                                                config_.render_delay.ms(),
                                                /*callback=*/this)),
      observer_(*observer),
      decoded_frame_id_cb_(nullptr) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  video_timing_->set_render_delay(config_.render_delay);
  video_stream_buffer_controller_.StartNextDecode(/*keyframe_required=*/true);
}

RenderingTracker::~RenderingTracker() {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  video_stream_buffer_controller_.Stop();
}

void RenderingTracker::SetDecodedFrameIdCallback(
    DecodedFrameIdCallback* absl_nonnull decoded_frame_id_cb) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  decoded_frame_id_cb_ = decoded_frame_id_cb;
}

void RenderingTracker::OnAssembledFrame(
    std::unique_ptr<EncodedFrame> assembled_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  // TODO(brandtr): Do something with the return value? Yes!
  video_stream_buffer_controller_.InsertFrame(std::move(assembled_frame));
}

void RenderingTracker::OnEncodedFrame(
    std::unique_ptr<EncodedFrame> encoded_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);

  // TODO(brandtr): Improve this simulate decode. Add some decode time (1-2ms),
  // and update VideoTiming accordingly.
  VideoFrame decoded_frame = SimulateDecode(*encoded_frame);

  observer_.OnDecodedFrame(*encoded_frame, vsbc_stats_.frames_dropped,
                           vsbc_stats_.jitter_buffer_minimum_delay,
                           vsbc_stats_.jitter_buffer_target_delay,
                           vsbc_stats_.jitter_buffer_delay);
  decoded_frame_id_cb_->OnDecodedFrameId(encoded_frame->Id());
  encoded_frame.reset();  // Explicitly delete the encoded frame.

  // TODO(brandtr): Can we improve this?
  video_timing_->StopDecodeTimer(TimeDelta::Zero(), env_.clock().CurrentTime());

  incoming_video_stream_->OnFrame(decoded_frame);

  video_stream_buffer_controller_.StartNextDecode(
      /*keyframe_required=*/false);
}

void RenderingTracker::OnDecodableFrameTimeout(TimeDelta wait_time) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  RTC_LOG(LS_WARNING) << "Decodable timeout: ssrc=" << config_.ssrc
                      << ", wait_ms=" << wait_time.ms()
                      << ", ts_ms=" << env_.clock().TimeInMilliseconds();
  // observer_.OnDecodableFrameTimeout(wait_time);
  video_stream_buffer_controller_.StartNextDecode(/*keyframe_required=*/true);
}

VideoFrame RenderingTracker::SimulateDecode(
    const EncodedFrame& encoded_frame) const {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  return VideoFrame::Builder()
      .set_video_frame_buffer(video_frame_buffer_)
      .set_timestamp_us(encoded_frame.RenderTimestamp()->us())
      .set_timestamp_rtp(encoded_frame.RtpTimestamp())
      // This needs to be unwrapped by the consumer.
      .set_id(static_cast<uint16_t>(encoded_frame.Id()))
      .set_packet_infos(encoded_frame.PacketInfos())
      .build();
}

void RenderingTracker::OnDroppedFrames(uint32_t frames_dropped) {
  vsbc_stats_.frames_dropped = frames_dropped;
}

void RenderingTracker::OnDecodableFrame(TimeDelta jitter_buffer_delay,
                                        TimeDelta jitter_buffer_target_delay,
                                        TimeDelta jitter_buffer_minimum_delay) {
  vsbc_stats_.jitter_buffer_minimum_delay = jitter_buffer_minimum_delay;
  vsbc_stats_.jitter_buffer_target_delay = jitter_buffer_target_delay;
  vsbc_stats_.jitter_buffer_delay = jitter_buffer_delay;
}

void RenderingTracker::OnFrame(const VideoFrame& decoded_frame) {
  // `IncomingVideoStream` will call back on its own TaskQueue, so we post over
  // to the `simulator_queue_` here...
  if (TaskQueueBase::Current() != simulator_queue_) {
    simulator_queue_->PostTask(
        [this, &decoded_frame]() { observer_.OnRenderedFrame(decoded_frame); });
    return;
  }
  // ...and in case that changes, we still call back here.
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  observer_.OnRenderedFrame(decoded_frame);
}

}  // namespace webrtc::video_frame_simulator
