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

#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/video/video_frame.h"
#include "api/video/video_frame_buffer.h"
#include "api/video/video_sink_interface.h"
#include "video/video_stream_buffer_controller.h"

namespace webrtc {

class RenderedFrameEvents {
 public:
  virtual ~RenderedFrameEvents() = default;
  virtual void OnDecodedFrame(const EncodedFrame& frame) = 0;
  virtual void OnRenderedFrame(const VideoFrame& frame) = 0;
};

// The `RenderedFrameSimulator` takes a sequence of assembled `EncodedFrame`s
// (belonging to the same SSRC), and produces a sequence of decoded and rendered
// `VideoFrame`s. This is done by calling the `VideoStreamBufferController` and
// passing the (fake) decoded frames through the `IncomingVideoStream`.
//
// The outputs of this class are interesting for evaluating the performance of
// the dejittering components of the video jitter buffer.
class RenderedFrameSimulator : public FrameSchedulingReceiver,
                               public VideoSinkInterface<VideoFrame>,
                               public VideoStreamBufferControllerStatsObserver {
 public:
  struct Config {
    // TODO(brandtr): Tune these.
    TimeDelta max_wait_for_keyframe = TimeDelta::Seconds(10);
    TimeDelta max_wait_for_frame = TimeDelta::Seconds(1);
    TimeDelta render_delay = TimeDelta::Millis(10);
  };

  RenderedFrameSimulator(Environment env,
                         uint32_t ssrc,
                         Config config,
                         std::unique_ptr<VCMTiming> video_timing,
                         RenderedFrameEvents* absl_nonnull observer);
  ~RenderedFrameSimulator();

  // Sets the decode callback, post construction.
  void SetDecodedCb(absl::AnyInvocable<void(int64_t) const> decoded_cb);

  // Inserts `assembled_frame` into the `VideoStreamBufferController`, and will
  // log any rendered frames to the `observer`.
  void InsertFrame(std::unique_ptr<EncodedFrame> encoded_frame);

  // Implements `FrameSchedulingReceiver`.
  void OnEncodedFrame(std::unique_ptr<EncodedFrame> encoded_frame) override;
  void OnDecodableFrameTimeout(TimeDelta wait_time) override;

  // Implements `VideoSinkInterface<VideoFrame>`.
  void OnFrame(const VideoFrame& decoded_frame) override;

  // Implements `VideoStreamBufferControllerStatsObserver`.
  void OnCompleteFrame(bool is_keyframe,
                       size_t size_bytes,
                       VideoContentType content_type) override;
  void OnDroppedFrames(uint32_t frames_dropped) override;
  void OnDecodableFrame(TimeDelta jitter_buffer_delay,
                        TimeDelta target_delay,
                        TimeDelta minimum_delay) override;
  void OnFrameBufferTimingsUpdated(int estimated_max_decode_time_ms,
                                   int current_delay_ms,
                                   int target_delay_ms,
                                   int jitter_delay_ms,
                                   int min_playout_delay_ms,
                                   int render_delay_ms) override;
  void OnTimingFrameInfoUpdated(const TimingFrameInfo& info) override;

 private:
  VideoFrame SimulateDecode(const EncodedFrame& encoded_frame) const;

  // Environment.
  SequenceChecker sequence_checker_;
  Environment env_;
  const uint32_t ssrc_;
  const Config config_;

  // Worker objects.
  std::unique_ptr<VCMTiming> video_timing_ RTC_GUARDED_BY(sequence_checker_);
  VideoStreamBufferController video_stream_buffer_controller_
      RTC_GUARDED_BY(sequence_checker_);
  absl::AnyInvocable<void(int64_t) const> decoded_cb_
      RTC_GUARDED_BY(sequence_checker_);
  scoped_refptr<VideoFrameBuffer> video_frame_buffer_
      RTC_GUARDED_BY(sequence_checker_);
  std::unique_ptr<VideoSinkInterface<VideoFrame>> incoming_video_stream_
      RTC_GUARDED_BY(sequence_checker_);

  // Output.
  RenderedFrameEvents& observer_;
};

}  // namespace webrtc

#endif  // VIDEO_TIMING_SIMULATOR_RENDERED_FRAME_SIMULATOR_H_
