/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef VIDEO_TIMING_SIMULATOR_RENDERED_FRAME_SIMULATOR_H_
#define VIDEO_TIMING_SIMULATOR_RENDERED_FRAME_SIMULATOR_H_

#include <memory>
#include <utility>

#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_base.h"
#include "api/video/i420_buffer.h"
#include "api/video/video_frame.h"
#include "api/video/video_frame_buffer.h"
#include "api/video/video_sink_interface.h"
#include "rtc_base/logging.h"
#include "video/render/incoming_video_stream.h"
#include "video/task_queue_frame_decode_scheduler.h"
#include "video/timing/simulator/metadata_tracker.h"
#include "video/video_stream_buffer_controller.h"

namespace webrtc {

class RenderedFrameSimulator : public VideoStreamBufferControllerStatsObserver,
                               public FrameSchedulingReceiver,
                               public VideoSinkInterface<VideoFrame> {
 public:
  // No need to configure these, since we can't control the sender in this
  // simulation.
  static constexpr TimeDelta kMaxWaitForKeyframe = TimeDelta::Seconds(10);
  static constexpr TimeDelta kMaxWaitForFrame = TimeDelta::Seconds(1);

  RenderedFrameSimulator(Environment env,
                         std::unique_ptr<VCMTiming> video_timing,
                         MetadataTracker* metadata_tracker)
      : env_(env),
        video_timing_(std::move(video_timing)),
        video_stream_buffer_controller_(
            &env.clock(),
            TaskQueueBase::Current(),
            video_timing_.get(),
            /*stats_proxy=*/this,
            /*receiver=*/this,
            kMaxWaitForKeyframe,
            kMaxWaitForFrame,
            std::make_unique<TaskQueueFrameDecodeScheduler>(
                &env_.clock(),
                TaskQueueBase::Current()),
            env_.field_trials()),
        video_frame_buffer_(I420Buffer::Create(/*width=*/1, /*height=*/1)),
        // TODO(brandtr): Configure delay as kRenderDelayMs=10;
        incoming_video_stream_(
            std::make_unique<IncomingVideoStream>(env_,
                                                  /*delay_ms=*/10,
                                                  /*callback=*/this)),
        metadata_tracker_(*metadata_tracker) {
    video_stream_buffer_controller_.StartNextDecode(/*keyframe_required*/ true);
  }

  ~RenderedFrameSimulator() { video_stream_buffer_controller_.Stop(); }

  void SetDecodedCb(absl::AnyInvocable<void(int64_t) const> decoded_cb) {
    decoded_cb_ = std::move(decoded_cb);
  }

  void InsertFrame(std::unique_ptr<EncodedFrame> encoded_frame) {
    video_stream_buffer_controller_.InsertFrame(std::move(encoded_frame));
  }

  // For RttMult.
  // void SetRtt(TimeDelta rtt);

  // Implements `VideoStreamBufferControllerStatsObserver`.
  // TODO(Brandtr): Move these to metadatatracker.
  void OnCompleteFrame(bool is_keyframe,
                       size_t size_bytes,
                       VideoContentType content_type) override {
    // Do nothing?
  }
  void OnDroppedFrames(uint32_t frames_dropped) override {
    // metadata_tracker.OnDroppedFrames(env.clock().now(), frames_dropped);
  }
  void OnDecodableFrame(TimeDelta jitter_buffer_delay,
                        TimeDelta target_delay,
                        TimeDelta minimum_delay) override {
    // metadata_tracker.OnJitterBufferLevels(now, jbd, tb, md);
  }
  void OnFrameBufferTimingsUpdated(int estimated_max_decode_time_ms,
                                   int current_delay_ms,
                                   int target_delay_ms,
                                   int jitter_delay_ms,
                                   int min_playout_delay_ms,
                                   int render_delay_ms) override {
    // metadata_tracker.OnJitterBufferLevels2(now, )
  }
  void OnTimingFrameInfoUpdated(const TimingFrameInfo& info) override {
    // metadata_tracker.OnTimingFrameInfo(now, ...);
  }

  // Implements `FrameSchedulingReceiver`.
  void OnEncodedFrame(std::unique_ptr<EncodedFrame> encoded_frame) override {
    RTC_LOG(LS_INFO) << "OnEncodedFrame. rtp=" << encoded_frame->RtpTimestamp()
                     << "@" << env_.clock().CurrentTime().ms<int>();
    decoded_cb_(encoded_frame->Id());
    // Fake decode: convert from `EncodedFrame` to `VideoFrame`.

    // TODO(brandtr): Move to anon cc.
    VideoFrame decoded_frame =
        VideoFrame::Builder()
            .set_timestamp_rtp(encoded_frame->RtpTimestamp())
            .set_timestamp_us(encoded_frame->RenderTimestamp()->us())
            .set_video_frame_buffer(video_frame_buffer_)
            .build();
    incoming_video_stream_->OnFrame(decoded_frame);
    video_stream_buffer_controller_.StartNextDecode(
        /*keyframe_required*/ false);
  }
  void OnDecodableFrameTimeout(TimeDelta wait_time) override {
    RTC_LOG(LS_INFO) << "OnDecodableFrameTimeout";
    // metadata_tracker_.OnDecodableFrameTimeout(wait_time);
    video_stream_buffer_controller_.StartNextDecode(/*keyframe_required*/ true);
  }

  // Implements `VideoSinkInterface<VideoFrame>`.
  void OnFrame(const VideoFrame& decoded_frame) override {
    RTC_LOG(LS_INFO) << "OnFrame. rtp=" << decoded_frame.rtp_timestamp() << "@"
                     << env_.clock().CurrentTime().ms<int>();
    metadata_tracker_.OnRenderedFrame(decoded_frame);
  }

 private:
  SequenceChecker sequence_checker_;
  Environment env_;

  std::unique_ptr<VCMTiming> video_timing_;
  VideoStreamBufferController video_stream_buffer_controller_;
  absl::AnyInvocable<void(int64_t) const> decoded_cb_;
  scoped_refptr<VideoFrameBuffer> video_frame_buffer_;
  std::unique_ptr<VideoSinkInterface<VideoFrame>> incoming_video_stream_;

  MetadataTracker& metadata_tracker_;
};

}  // namespace webrtc

#endif  // VIDEO_TIMING_SIMULATOR_RENDERED_FRAME_SIMULATOR_H_
