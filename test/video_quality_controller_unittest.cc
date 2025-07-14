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

constexpr Resolution k2K({1920, 1080});
constexpr Resolution k3K({2880, 1620});
constexpr Resolution k4K({3840, 2160});
constexpr TimeDelta kStatisticsUpdateThrottlingTime = TimeDelta::Seconds(1);
constexpr TimeDelta kResolutionUpdateThrottlingTime = TimeDelta::Seconds(5);

TEST(VideoQualityControllerTest, DecreasesResolutionWhenQpReachesBadThreshold) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 100,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 106 * 100},
                         /*time_passed=*/kResolutionUpdateThrottlingTime),
              Optional(Eq(k2K)));
}

TEST(VideoQualityControllerTest,
     DecreasesResolutionWhenFrameDropReachesBadThreshold) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 45,
                          .dropped_frame_count = 55,
                          .encoded_qp_sum = 1 * 45},
                         /*time_passed=*/kResolutionUpdateThrottlingTime),
              Optional(Eq(k2K)));
}

TEST(VideoQualityControllerTest,
     IncreasesResolutionWhenQpReachesGoodThreshold) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k2K,
                          .encoded_frame_count = 100,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 44 * 100},
                         /*time_passed=*/kResolutionUpdateThrottlingTime),
              Optional(Eq(k4K)));
}

TEST(VideoQualityControllerTest,
     IncreasesResolutionWhenFrameDropQpReachesGoodThreshold) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k2K,
                          .encoded_frame_count = 95,
                          .dropped_frame_count = 5,
                          .encoded_qp_sum = 1 * 95},
                         /*time_passed=*/kResolutionUpdateThrottlingTime),
              Optional(Eq(k4K)));
}

TEST(VideoQualityControllerTest, KeepsResolution) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 100,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 75 * 100},
                         /*time_passed=*/kResolutionUpdateThrottlingTime),
              Eq(std::nullopt));

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k2K,
                          .encoded_frame_count = 200,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 75 * 200},
                         /*time_passed=*/kResolutionUpdateThrottlingTime),
              Eq(std::nullopt));
}

TEST(VideoQualityControllerTest, ThrottleResolutionIncrease) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 100,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 999 * 120},
                         /*time_passed=*/kResolutionUpdateThrottlingTime -
                             TimeDelta::Seconds(1)),
              Eq(std::nullopt));

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 150,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 999 * 150},
                         /*time_passed=*/TimeDelta::Seconds(1)),
              Optional(Eq(k2K)));
}

TEST(VideoQualityControllerTest, ThrottleStatisticsUpdate) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  // QP is in between [good, bad].
  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 150,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 75 * 150},
                         /*time_passed=*/kResolutionUpdateThrottlingTime),
              Eq(std::nullopt));

  // QP jumps up rapidly. Adaptation is throttled by statistics update
  // throttling.
  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 165,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 75 * 150 + 999 * 15},
                         /*time_passed=*/kStatisticsUpdateThrottlingTime / 2),
              Eq(std::nullopt));

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 180,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 75 * 150 + 999 * 30},
                         /*time_passed=*/kStatisticsUpdateThrottlingTime / 2),
              Optional(Eq(k2K)));
}

TEST(VideoQualityControllerTest, KeepsAspectRatio) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k3K,
                          .encoded_resolution = k3K,
                          .encoded_frame_count = 100,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 106 * 100},
                         /*time_passed=*/kResolutionUpdateThrottlingTime),
              Optional(Eq(k2K)));
}

TEST(VideoQualityControllerTest, ApplySettingsFromFieldTrial) {
  auto qc = CreateVideoQualityController(
      CreateTestFieldTrials("VideoQualityController/enable:1"
                            ",good_qp:0"
                            ",bad_qp:100"
                            ",resolution_update_throttling_time:1s"
                            ",statistics_update_throttling_time:1s"
                            ",qp_filter_base:0.5/"));

  // QP smoother initialized with (good_qp + bad_qp) / 2. With 0.5 smoothing
  // factor base value, output is expected to reach bad_qp in 1 second if QP
  // increases to 150: (0.5^1)*50 + (1-0.5^1)*x -> x = 150.
  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 1,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 150},
                         /*time_passed=*/TimeDelta::Seconds(1)),
              Optional(Eq(k2K)));
}

}  // namespace
}  // namespace test
}  // namespace webrtc