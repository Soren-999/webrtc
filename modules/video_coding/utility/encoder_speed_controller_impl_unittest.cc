/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <optional>

#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "api/video_codecs/encoder_speed_controller.h"
#include "test/gmock.h"
#include "test/gtest.h"

using ::testing::Eq;

namespace webrtc {
namespace {
constexpr TimeDelta kFrameInterval = TimeDelta::Seconds(1.0 / 30.0);

EncoderSpeedController::Config GetDefaultConfig() {
  EncoderSpeedController::Config config;
  config.speed_levels = {{.key_frame_speed = 5, .base_layer_speed = 5},
                         {.key_frame_speed = 6, .base_layer_speed = 6},
                         {.key_frame_speed = 7, .base_layer_speed = 7}};
  config.start_speed_index = 1;
  return config;
}
}  // namespace

TEST(EncoderSpeedControllerTest, CreateFailsWithEmptySpeedLevels) {
  EncoderSpeedController::Config config;
  config.speed_levels = {};
  EXPECT_EQ(EncoderSpeedController::Create(config, kFrameInterval), nullptr);
}

TEST(EncoderSpeedControllerTest, CreateFailsWithInvalidStartSpeedIndex) {
  EncoderSpeedController::Config config;
  config.speed_levels = {{.key_frame_speed = 5, .base_layer_speed = 5}};
  config.start_speed_index = -1;  // Invalid index

  EXPECT_EQ(EncoderSpeedController::Create(config, kFrameInterval), nullptr);

  config.start_speed_index = 1;
  EXPECT_EQ(EncoderSpeedController::Create(config, kFrameInterval), nullptr);
}

TEST(EncoderSpeedControllerTest, CreateFailsWithInvalidFrameInterval) {
  EncoderSpeedController::Config config = GetDefaultConfig();
  EXPECT_EQ(EncoderSpeedController::Create(config, TimeDelta::Zero()), nullptr);
  EXPECT_EQ(EncoderSpeedController::Create(config, TimeDelta::Millis(-1)),
            nullptr);
  EXPECT_EQ(EncoderSpeedController::Create(config, TimeDelta::PlusInfinity()),
            nullptr);
}

TEST(EncoderSpeedControllerTest, CreateFailsWithMiddleLayerWithoutTopLayer) {
  EncoderSpeedController::Config config;
  config.speed_levels = {
      {.key_frame_speed = 5,
       .base_layer_speed = 5,
       .middle_layer_speed = 5,
       .top_layer_speed = std::nullopt}};  // Middle layer present, no top layer
  config.start_speed_index = 0;
  EXPECT_EQ(EncoderSpeedController::Create(config, kFrameInterval), nullptr);
}

TEST(EncoderSpeedControllerTest, CreateFailsWithInconsistentTemporalLayers) {
  EncoderSpeedController::Config config;
  config.speed_levels = {
      {.key_frame_speed = 5, .base_layer_speed = 5},  // 1 temporal layer
      {.key_frame_speed = 6,
       .base_layer_speed = 6,
       .middle_layer_speed = 7}};  // 2 temporal layers
  config.start_speed_index = 0;    // Start at the first level

  // Expect failure due to inconsistent temporal layer configurations
  EXPECT_EQ(EncoderSpeedController::Create(config, kFrameInterval), nullptr);

  config.start_speed_index = 1;
  EXPECT_EQ(EncoderSpeedController::Create(config, kFrameInterval), nullptr);
}

TEST(EncoderSpeedControllerTest, GetEncodeSettingsBaseLayers) {
  EncoderSpeedController::Config config = GetDefaultConfig();
  auto controller = EncoderSpeedController::Create(config, kFrameInterval);
  ASSERT_NE(controller, nullptr);

  EncoderSpeedController::FrameEncodingInfo frame_info = {
      .frame_type = EncoderSpeedController::FrameType::kBaseLayer,
      .timestamp = Timestamp::Millis(0)};

  // Starts at index 1 (speed 6)
  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 6);

  // Simulate high encode time to increase speed
  for (int i = 0; i < 10; ++i) {
    controller->OnEncodedFrame({.speed = 6,
                                .encode_time = kFrameInterval * 2,
                                .qp = 30,
                                .frame_info = frame_info},
                               std::nullopt);
  }
  // Speed should increase to 7
  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 7);

  // Simulate low encode time to decrease speed
  for (int i = 0; i < 20; ++i) {
    controller->OnEncodedFrame({.speed = 7,
                                .encode_time = kFrameInterval / 10,
                                .qp = 30,
                                .frame_info = frame_info},
                               std::nullopt);
  }
  // Speed should decrease to 6
  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 6);
}

TEST(EncoderSpeedControllerTest, GetEncodeSettingsKeyFrame) {
  EncoderSpeedController::Config config = GetDefaultConfig();
  auto controller = EncoderSpeedController::Create(config, kFrameInterval);
  ASSERT_NE(controller, nullptr);

  EncoderSpeedController::FrameEncodingInfo frame_info = {
      .frame_type = EncoderSpeedController::FrameType::kKeyFrame,
      .timestamp = Timestamp::Millis(0)};

  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 6);
}

TEST(EncoderSpeedControllerTest, GetEncodeSettingsWithTemporalLayers) {
  EncoderSpeedController::Config config;
  config.speed_levels = {{.key_frame_speed = 5,
                          .base_layer_speed = 5,
                          .middle_layer_speed = 6,
                          .top_layer_speed = 7},
                         {.key_frame_speed = 6,
                          .base_layer_speed = 6,
                          .middle_layer_speed = 7,
                          .top_layer_speed = 8}};
  config.start_speed_index = 0;
  auto controller = EncoderSpeedController::Create(config, kFrameInterval);
  ASSERT_NE(controller, nullptr);

  EncoderSpeedController::FrameEncodingInfo frame_info = {
      .timestamp = Timestamp::Millis(0)};

  frame_info.frame_type = EncoderSpeedController::FrameType::kBaseLayer;
  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 5);

  frame_info.frame_type = EncoderSpeedController::FrameType::kMiddleLayer;
  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 6);

  frame_info.frame_type = EncoderSpeedController::FrameType::kTopLayer;
  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 7);
}

TEST(EncoderSpeedControllerTest, StaysAtMaxSpeed) {
  EncoderSpeedController::Config config = GetDefaultConfig();
  config.start_speed_index = 2;  // Start at max speed
  auto controller = EncoderSpeedController::Create(config, kFrameInterval);
  ASSERT_NE(controller, nullptr);

  EncoderSpeedController::FrameEncodingInfo frame_info = {
      .frame_type = EncoderSpeedController::FrameType::kBaseLayer,
      .timestamp = Timestamp::Millis(0)};

  for (int i = 0; i < 20; ++i) {
    controller->OnEncodedFrame(
        {.speed = 7,
         .encode_time = kFrameInterval * 2,  // High encode time
         .qp = 30,
         .frame_info = frame_info},
        std::nullopt);
  }

  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed,
            7);  // Still at max speed
}

TEST(EncoderSpeedControllerTest, StaysAtMinSpeed) {
  EncoderSpeedController::Config config = GetDefaultConfig();
  config.start_speed_index = 0;  // Start at min speed
  auto controller = EncoderSpeedController::Create(config, kFrameInterval);
  ASSERT_NE(controller, nullptr);

  EncoderSpeedController::FrameEncodingInfo frame_info = {
      .frame_type = EncoderSpeedController::FrameType::kBaseLayer,
      .timestamp = Timestamp::Millis(0)};

  for (int i = 0; i < 20; ++i) {
    controller->OnEncodedFrame(
        {.speed = 5,
         .encode_time = kFrameInterval / 10,  // Low encode time
         .qp = 30,
         .frame_info = frame_info},
        std::nullopt);
  }

  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed,
            5);  // Still at min speed
}

TEST(EncoderSpeedControllerTest, IncreasesSpeedOnLowQp) {
  EncoderSpeedController::Config config = GetDefaultConfig();
  config.speed_levels[1].min_qp = 20;
  config.start_speed_index = 1;
  auto controller = EncoderSpeedController::Create(config, kFrameInterval);
  ASSERT_NE(controller, nullptr);

  EncoderSpeedController::FrameEncodingInfo frame_info = {
      .frame_type = EncoderSpeedController::FrameType::kBaseLayer,
      .timestamp = Timestamp::Millis(0)};

  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 6);

  // Simulate low QP, normal encode time
  for (int i = 0; i < 20; ++i) {
    controller->OnEncodedFrame({.speed = 6,
                                .encode_time = kFrameInterval * 0.6,
                                .qp = 10,
                                .frame_info = frame_info},
                               std::nullopt);
  }
  // Speed should increase to 7 due to low QP
  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 7);
}

TEST(EncoderSpeedControllerTest, DoesNotDecreaseSpeedIfQpIsTooLow) {
  EncoderSpeedController::Config config = GetDefaultConfig();
  config.speed_levels[0].min_qp = 20;  // Min QP for speed 5 is 20
  config.start_speed_index = 1;
  auto controller = EncoderSpeedController::Create(config, kFrameInterval);
  ASSERT_NE(controller, nullptr);

  EncoderSpeedController::FrameEncodingInfo frame_info = {
      .frame_type = EncoderSpeedController::FrameType::kBaseLayer,
      .timestamp = Timestamp::Millis(0)};

  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 6);

  // Simulate low encode time but also low QP
  for (int i = 0; i < 20; ++i) {
    controller->OnEncodedFrame({.speed = 6,
                                .encode_time = kFrameInterval / 10,
                                .qp = 10,
                                .frame_info = frame_info},
                               std::nullopt);
  }
  // Speed should NOT decrease to 5 because QP is below the next level's min_qp
  EXPECT_EQ(controller->GetEncodeSettings(frame_info).speed, 6);
}
}  // namespace webrtc
