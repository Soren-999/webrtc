// Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the LICENSE file in the root of the source
// tree. An additional intellectual property rights grant can be found
// in the file PATENTS.  All contributing project authors may
// be found in the AUTHORS file in the root of the source tree.

#include "rtc_base/experiments/encoder_speed_controller_experiment.h"

#include "api/field_trials.h"
#include "api/video/video_codec_type.h"
#include "api/video_codecs/video_codec.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

TEST(EncoderSpeedControllerExperimentTest, DisabledByDefault) {
  FieldTrials field_trials("");
  EncoderSpeedControllerExperiment config(field_trials);
  EXPECT_FALSE(config.IsEnabled());
}

TEST(EncoderSpeedControllerExperimentTest, Enabled) {
  FieldTrials field_trials("WebRTC-EncoderSpeedController/Enabled/");
  EncoderSpeedControllerExperiment config(field_trials);
  EXPECT_TRUE(config.IsEnabled());
}

TEST(EncoderSpeedControllerExperimentTest, ExplicitlyDisabled) {
  FieldTrials field_trials("WebRTC-EncoderSpeedController/Disabled/");
  EncoderSpeedControllerExperiment config(field_trials);
  EXPECT_FALSE(config.IsEnabled());
}

TEST(EncoderSpeedControllerExperimentTest, DefaultComplexity) {
  FieldTrials field_trials("WebRTC-EncoderSpeedController/Enabled/");

  EncoderSpeedControllerExperiment config(field_trials);

  EXPECT_EQ(config.GetComplexity(kVideoCodecVP8, /*is_screenshare=*/false),
            VideoCodecComplexity::kComplexityNormal);
  EXPECT_EQ(config.GetComplexity(kVideoCodecAV1, /*is_screenshare=*/true),
            VideoCodecComplexity::kComplexityNormal);
}

TEST(EncoderSpeedControllerExperimentTest, PerCodecComplexity) {
  FieldTrials field_trials(
      "WebRTC-EncoderSpeedController/"  // Enabled by key presence
      "av1_camera:high,av1_screenshare:low,vp8_camera:max/");

  EncoderSpeedControllerExperiment config(field_trials);
  EXPECT_TRUE(config.IsEnabled());

  // AV1
  EXPECT_EQ(config.GetComplexity(kVideoCodecAV1, /*is_screenshare=*/false),
            VideoCodecComplexity::kComplexityHigh);
  EXPECT_EQ(config.GetComplexity(kVideoCodecAV1, /*is_screenshare=*/true),
            VideoCodecComplexity::kComplexityLow);

  // VP8
  EXPECT_EQ(config.GetComplexity(kVideoCodecVP8, /*is_screenshare=*/false),
            VideoCodecComplexity::kComplexityMax);
  EXPECT_EQ(config.GetComplexity(kVideoCodecVP8, /*is_screenshare=*/true),
            VideoCodecComplexity::kComplexityNormal);  // Default

  // VP9 (Not specified)
  EXPECT_EQ(config.GetComplexity(kVideoCodecVP9, /*is_screenshare=*/false),
            VideoCodecComplexity::kComplexityNormal);
  EXPECT_EQ(config.GetComplexity(kVideoCodecVP9, /*is_screenshare=*/true),
            VideoCodecComplexity::kComplexityNormal);
}

TEST(EncoderSpeedControllerExperimentTest, InvalidCodecComplexityValue) {
  FieldTrials field_trials(
      "WebRTC-EncoderSpeedController/"
      "av1_camera:invalid,vp8_screenshare:max/");

  EncoderSpeedControllerExperiment config(field_trials);
  EXPECT_TRUE(config.IsEnabled());
  EXPECT_EQ(config.GetComplexity(kVideoCodecAV1, /*is_screenshare=*/false),
            VideoCodecComplexity::kComplexityNormal);  // Invalid value
  EXPECT_EQ(config.GetComplexity(kVideoCodecVP8, /*is_screenshare=*/true),
            VideoCodecComplexity::kComplexityMax);
}

}  // namespace

}  // namespace webrtc
