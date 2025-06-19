/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "test/video_quality_controller.h"

#include "api/units/time_delta.h"
#include "api/video/resolution.h"
#include "test/create_test_field_trials.h"
#include "test/gmock.h"
#include "test/gtest.h"

namespace webrtc {
namespace test {
namespace {
using ::testing::Eq;
using ::testing::Optional;

TEST(VideoQualityControllerTest, Downgrade) {
  auto qc = CreateVideoQualityController(
      CreateTestFieldTrials("VideoQualityController/"
                            "bad_qp:100,"
                            "good_qp:50,"
                            "downgrade_throttling_time:5000ms,"
                            "min_adapted_pixel_count:10000/"));
  
  EXPECT_THAT(qc->Update({.capture_resolution = Resolution({200, 200}),
                          .encoded_resolution = Resolution({200, 200}),
                          .encoded_frame_count = 10,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 10},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Optional(Eq(Resolution({100, 100}))));
}

TEST(VideoQualityControllerTest, Upgrade) {
  auto qc = CreateVideoQualityController(
      CreateTestFieldTrials("VideoQualityController/"
                            "bad_qp:100,"
                            "good_qp:50,"
                            "downgrade_throttling_time:5000ms,"
                            "min_adapted_pixel_count:10000/"));
  
  EXPECT_THAT(qc->Update({.capture_resolution = Resolution({200, 200}),
                          .encoded_resolution = Resolution({100, 100}),
                          .encoded_frame_count = 10,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 50 * 10},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Optional(Eq(Resolution({200, 200}))));
}

TEST(VideoQualityControllerTest, Keep) {
  auto qc = CreateVideoQualityController(
      CreateTestFieldTrials("VideoQualityController/"
                            "bad_qp:100,"
                            "good_qp:50,"
                            "downgrade_throttling_time:5000ms,"
                            "min_adapted_pixel_count:10000/"));
  
  EXPECT_THAT(qc->Update({.capture_resolution = Resolution({200, 200}),
                          .encoded_resolution = Resolution({200, 200}),
                          .encoded_frame_count = 10,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 75 * 10},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Eq(std::nullopt));

  EXPECT_THAT(qc->Update({.capture_resolution = Resolution({200, 200}),
                          .encoded_resolution = Resolution({100, 100}),
                          .encoded_frame_count = 20,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 75 * 20},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Eq(std::nullopt));
}

TEST(VideoQualityControllerTest, ThrottleDowngrade) {
  auto qc = CreateVideoQualityController(
      CreateTestFieldTrials("VideoQualityController/"
                            "bad_qp:100,"
                            "good_qp:50,"
                            "downgrade_throttling_time:5000ms,"
                            "min_adapted_pixel_count:10000/"));
  
  EXPECT_THAT(qc->Update({.capture_resolution = Resolution({200, 200}),
                          .encoded_resolution = Resolution({200, 200}),
                          .encoded_frame_count = 30 * 4,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 30 * 4},
                         /*time_passed=*/TimeDelta::Seconds(4)),
              Eq(std::nullopt));

  EXPECT_THAT(qc->Update({.capture_resolution = Resolution({200, 200}),
                          .encoded_resolution = Resolution({200, 200}),
                          .encoded_frame_count = 30,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 30},
                         /*time_passed=*/TimeDelta::Seconds(1)),
              Optional(Eq(Resolution({100, 100}))));
}


}  // namespace
}  // namespace test
}  // namespace webrtc