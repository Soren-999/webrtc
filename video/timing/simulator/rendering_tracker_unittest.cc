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
#include <utility>

#include "api/sequence_checker.h"
#include "api/units/time_delta.h"
#include "api/video/encoded_frame.h"
#include "api/video/video_frame.h"
#include "modules/video_coding/timing/timing.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "video/timing/simulator/assembler.h"
#include "video/timing/simulator/test_utils.h"

namespace webrtc::video_timing_simulator {
namespace {

using ::testing::_;
using ::testing::Eq;
using ::testing::InSequence;
using ::testing::NiceMock;

constexpr uint32_t kSsrc = 123456;

class MockRenderingTrackerEvents : public RenderingTrackerEvents {
 public:
  MOCK_METHOD(void,
              OnDecodedFrame,
              (const EncodedFrame& decoded_frame,
               int frames_dropped,
               TimeDelta jitter_buffer_minimum_delay,
               TimeDelta jitter_buffer_target_delay,
               TimeDelta jitter_buffer_delay),
              (override));
  MOCK_METHOD(void,
              OnRenderedFrame,
              (const VideoFrame& rendered_frame),
              (override));
};

class MockDecodedFrameIdCallback : public DecodedFrameIdCallback {
 public:
  MOCK_METHOD(void, OnDecodedFrameId, (int64_t frame_id), (override));
};

class RenderingTrackerTest : public SimulatedTimeTestFixture {
 protected:
  RenderingTrackerTest() : done_(false) {
    SendTask([this]() {
      RTC_DCHECK_RUN_ON(queue_ptr_);
      rendering_tracker_ = std::make_unique<RenderingTracker>(
          env_,
          RenderingTracker::Config{
              .ssrc = kSsrc,
              .max_wait_for_keyframe = TimeDelta::Millis(200),
              .max_wait_for_frame = TimeDelta::Millis(3000),
              .render_delay = TimeDelta::Millis(10)},
          std::make_unique<VCMTiming>(&env_.clock(), env_.field_trials()),
          &rendering_tracker_events_);
      rendering_tracker_->SetDecodedFrameIdCallback(&decoded_frame_id_cb_);
    });
  }
  ~RenderingTrackerTest() {
    SendTask([this]() {
      RTC_DCHECK_RUN_ON(queue_ptr_);
      rendering_tracker_.reset();
    });
  }

  void OnAssembledFrame(std::unique_ptr<EncodedFrame> assembled_frame) {
    SendTask([this, assembled_frame = std::move(assembled_frame)]() mutable {
      RTC_DCHECK_RUN_ON(queue_ptr_);
      rendering_tracker_->OnAssembledFrame(std::move(assembled_frame));
    });
  }

  // Expectations.
  MockRenderingTrackerEvents rendering_tracker_events_;
  NiceMock<MockDecodedFrameIdCallback> decoded_frame_id_cb_;

  // Object under test.
  std::unique_ptr<RenderingTracker> rendering_tracker_;

  // Wait synchronization.
  bool done_;
};

TEST_F(RenderingTrackerTest, KeyframeIsDecodedImmediately) {
  SingleLayerEncodedFrameGenerator generator;
  auto keyframe = generator.NextEncodedFrame();

  EXPECT_THAT(keyframe->num_references, Eq(0));
  EXPECT_CALL(rendering_tracker_events_,
              OnDecodedFrame(EncodedFrameWithId(0), _, _, _, _));
  EXPECT_CALL(decoded_frame_id_cb_, OnDecodedFrameId(0));
  OnAssembledFrame(std::move(keyframe));
  // No wait -> `OnDecodedFrame` was called upon immediately.
}

TEST_F(RenderingTrackerTest, DeltaFrameIsNeverDecoded) {
  SingleLayerEncodedFrameGenerator generator;
  auto keyframe = generator.NextEncodedFrame();
  auto delta_frame = generator.NextEncodedFrame();

  EXPECT_THAT(delta_frame->num_references, Eq(1));
  EXPECT_CALL(rendering_tracker_events_, OnDecodedFrame(_, _, _, _, _))
      .Times(0);
  EXPECT_CALL(decoded_frame_id_cb_, OnDecodedFrameId(0)).Times(0);
  OnAssembledFrame(std::move(delta_frame));
  time_controller_.AdvanceTime(TimeDelta::Seconds(10));
}

TEST_F(RenderingTrackerTest, KeyframeAndDeltaFrameAreDecoded) {
  SingleLayerEncodedFrameGenerator generator;
  auto keyframe = generator.NextEncodedFrame();
  auto delta_frame = generator.NextEncodedFrame();

  {
    InSequence seq;
    EXPECT_CALL(rendering_tracker_events_,
                OnDecodedFrame(EncodedFrameWithId(0), _, _, _, _));
    EXPECT_CALL(decoded_frame_id_cb_, OnDecodedFrameId(0));
    OnAssembledFrame(std::move(keyframe));

    EXPECT_CALL(rendering_tracker_events_,
                OnDecodedFrame(EncodedFrameWithId(1), _, _, _, _))
        .WillOnce([this] { done_ = true; });
    EXPECT_CALL(decoded_frame_id_cb_, OnDecodedFrameId(1));
    time_controller_.AdvanceTime(TimeDelta::Millis(33));  // 30 fps.
    OnAssembledFrame(std::move(delta_frame));
    time_controller_.Wait([this] { return done_; });
  }
}

TEST_F(RenderingTrackerTest, ReorderedKeyframeAndDeltaFrameAreDecoded) {
  SingleLayerEncodedFrameGenerator generator;
  auto keyframe = generator.NextEncodedFrame();
  auto delta_frame = generator.NextEncodedFrame();

  {
    InSequence seq;
    OnAssembledFrame(std::move(delta_frame));
    EXPECT_CALL(rendering_tracker_events_,
                OnDecodedFrame(EncodedFrameWithId(0), _, _, _, _));
    EXPECT_CALL(decoded_frame_id_cb_, OnDecodedFrameId(0));
    EXPECT_CALL(rendering_tracker_events_,
                OnDecodedFrame(EncodedFrameWithId(1), _, _, _, _))
        .WillOnce([this] { done_ = true; });
    EXPECT_CALL(decoded_frame_id_cb_, OnDecodedFrameId(1));
    time_controller_.AdvanceTime(TimeDelta::Millis(33));  // 30 fps.
    OnAssembledFrame(std::move(keyframe));
    time_controller_.Wait([this] { return done_; });
  }
}

TEST_F(RenderingTrackerTest, TwoTemporalLayerGoPsAreDecoded) {
  TemporalLayersEncodedFrameGenerator generator;
  {
    InSequence seq;
    for (int i = 0; i < 7; ++i) {
      EXPECT_CALL(rendering_tracker_events_,
                  OnDecodedFrame(EncodedFrameWithId(i), _, _, _, _));
      time_controller_.AdvanceTime(TimeDelta::Millis(33));  // 30 fps.
      OnAssembledFrame(generator.NextEncodedFrame());
    }
    EXPECT_CALL(rendering_tracker_events_,
                OnDecodedFrame(EncodedFrameWithId(7), _, _, _, _))
        .WillOnce([this] { done_ = true; });
    time_controller_.AdvanceTime(TimeDelta::Millis(33));  // 30 fps.
    OnAssembledFrame(generator.NextEncodedFrame());
    time_controller_.Wait([this] { return done_; });
  }
}

// TODO(brandtr): Tests for the jitter buffer stats.

}  // namespace
}  // namespace webrtc::video_timing_simulator
