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

TEST(VideoQualityControllerTest, DowngradeResolution) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 10,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 10},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Optional(Eq(k2K)));
}

TEST(VideoQualityControllerTest, UpgradeResolution) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k2K,
                          .encoded_frame_count = 10,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 50 * 10},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Optional(Eq(k4K)));
}

TEST(VideoQualityControllerTest, KeepResolution) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 10,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 75 * 10},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Eq(std::nullopt));

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k2K,
                          .encoded_frame_count = 20,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 75 * 20},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Eq(std::nullopt));
}

TEST(VideoQualityControllerTest, ThrottleResolutionDowngrade) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 120,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 120},
                         /*time_passed=*/TimeDelta::Seconds(4)),
              Eq(std::nullopt));

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 150,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 150},
                         /*time_passed=*/TimeDelta::Seconds(1)),
              Optional(Eq(k2K)));
}

TEST(VideoQualityControllerTest, ThrottleStatisticsUpdate) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 150,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 150 - 1},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Eq(std::nullopt));

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 165,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 150 - 1 + 200 * 15},
                         /*time_passed=*/TimeDelta::Millis(500)),
              Eq(std::nullopt));

  EXPECT_THAT(qc->Update({.capture_resolution = k4K,
                          .encoded_resolution = k4K,
                          .encoded_frame_count = 180,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 150 - 1 + 200 * 15 * 2},
                         /*time_passed=*/TimeDelta::Millis(500)),
              Optional(Eq(k2K)));
}

TEST(VideoQualityControllerTest, DowngradeKeepsAspectRatio) {
  auto qc = CreateVideoQualityController(CreateTestFieldTrials());

  EXPECT_THAT(qc->Update({.capture_resolution = k3K,
                          .encoded_resolution = k3K,
                          .encoded_frame_count = 10,
                          .dropped_frame_count = 0,
                          .encoded_qp_sum = 100 * 10},
                         /*time_passed=*/TimeDelta::Seconds(5)),
              Optional(Eq(k2K)));
}

}  // namespace
}  // namespace test
}  // namespace webrtc