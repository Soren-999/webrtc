/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "modules/audio_processing/stereo_remixer/saturation_estimator.h"

#include <algorithm>
#include <tuple>

#include "api/array_view.h"
#include "modules/audio_processing/test/audio_buffer_tools.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

void PopulateAudioBuffer(float sample_value, AudioBuffer& audio_buffer) {
  for (size_t ch = 0; ch < audio_buffer.num_channels(); ++ch) {
    ArrayView<float> channel_data(&audio_buffer.channels()[ch][0],
                                  audio_buffer.num_frames());
    std::fill(channel_data.begin(), channel_data.end(), sample_value);
  }
}

constexpr float kThresholdForActiveAudio = 100.0f;
constexpr float kThresholdForSaturatedAudio = 32000.0f;

}  // namespace

class SaturationDetectorParametrizedTest
    : public ::testing::Test,
      public ::testing::WithParamInterface<std::tuple<int, int, float>> {};

INSTANTIATE_TEST_SUITE_P(
    MultiDcLevels,
    SaturationDetectorParametrizedTest,
    ::testing::Combine(::testing::Values(2),
                       ::testing::Values(16000, 32000, 48000),
                       ::testing::Values(0.0f, -5.1f, 10.7f)));

TEST_P(SaturationDetectorParametrizedTest, VerifyNumberOfChannels) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float dc_level = std::get<2>(GetParam());

  const std::array<float, 2> dc_levels = {dc_level, dc_level};
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);

  constexpr float kSampleValue = 0.0f;
  for (int sign = -1; sign <= 1; sign += 2) {
    SaturationEstimator estimator(
        /*num_samples_per_channel=*/sample_rate_hz / 100);
    EXPECT_EQ(estimator.GetNumFramesSinceActivity().size(), num_channels);
    EXPECT_EQ(estimator.GetSaturationFactors().size(), num_channels);

    PopulateAudioBuffer(sign * kSampleValue, audio_buffer);
    constexpr int kNumFramesToAnalyze = 10;
    for (int k = 0; k < kNumFramesToAnalyze; ++k) {
      estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                              audio_buffer.num_frames()),
                       ArrayView<const float>(audio_buffer.channels_const()[1],
                                              audio_buffer.num_frames()),
                       dc_levels);
      EXPECT_EQ(estimator.GetNumFramesSinceActivity().size(), num_channels);
      EXPECT_EQ(estimator.GetSaturationFactors().size(), num_channels);
    }
  }
}

TEST_P(SaturationDetectorParametrizedTest, VerifyLowValueActivityDetection) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float dc_level = std::get<2>(GetParam());

  const std::array<float, 2> dc_levels = {dc_level, dc_level};
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);

  constexpr float kSampleValue = kThresholdForActiveAudio - 3.0f;
  for (int sign = -1; sign <= 1; sign += 2) {
    SaturationEstimator estimator(
        /*num_samples_per_channel=*/sample_rate_hz / 100);
    PopulateAudioBuffer(sign * kSampleValue, audio_buffer);

    constexpr int kNumFramesToAnalyze = 10;
    for (int k = 0; k < kNumFramesToAnalyze; ++k) {
      estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                              audio_buffer.num_frames()),
                       ArrayView<const float>(audio_buffer.channels_const()[1],
                                              audio_buffer.num_frames()),
                       dc_levels);
      ArrayView<const int, 2> num_frames_since_activity =
          estimator.GetNumFramesSinceActivity();
      EXPECT_THAT(std::vector<int>(num_frames_since_activity.begin(),
                                   num_frames_since_activity.end()),
                  testing::Each(k + 1));
    }
  }
}

TEST_P(SaturationDetectorParametrizedTest,
       VerifySufficientlyLargeValueActivityDetection) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float dc_level = std::get<2>(GetParam());

  const std::array<float, 2> dc_levels = {dc_level, dc_level};
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);

  constexpr float kSampleValue = kThresholdForActiveAudio + 1.0f;
  for (int sign = -1; sign <= 1; sign += 2) {
    SaturationEstimator estimator(
        /*num_samples_per_channel=*/sample_rate_hz / 100);
    PopulateAudioBuffer(sign * kSampleValue, audio_buffer);

    constexpr int kNumFramesToAnalyze = 10;
    for (int k = 0; k < kNumFramesToAnalyze; ++k) {
      estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                              audio_buffer.num_frames()),
                       ArrayView<const float>(audio_buffer.channels_const()[1],
                                              audio_buffer.num_frames()),
                       dc_levels);

      ArrayView<const int, 2> num_frames_since_activity =
          estimator.GetNumFramesSinceActivity();
      EXPECT_THAT(std::vector<int>(num_frames_since_activity.begin(),
                                   num_frames_since_activity.end()),
                  testing::Each(0));
    }
  }
}

TEST_P(SaturationDetectorParametrizedTest,
       VerifyVerifyActivityDetectionTransientBehavior) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float dc_level = std::get<2>(GetParam());

  const std::array<float, 2> dc_levels = {dc_level, dc_level};
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);

  constexpr float kSampleValueNoActivity = kThresholdForActiveAudio - 3.0f;
  for (int sign = -1; sign <= 1; sign += 2) {
    SaturationEstimator estimator(
        /*num_samples_per_channel=*/sample_rate_hz / 100);

    estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                            audio_buffer.num_frames()),
                     ArrayView<const float>(audio_buffer.channels_const()[1],
                                            audio_buffer.num_frames()),
                     dc_levels);

    ArrayView<const int, 2> num_frames_since_activity1 =
        estimator.GetNumFramesSinceActivity();
    EXPECT_THAT(std::vector<int>(num_frames_since_activity1.begin(),
                                 num_frames_since_activity1.end()),
                testing::Each(1));

    estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                            audio_buffer.num_frames()),
                     ArrayView<const float>(audio_buffer.channels_const()[1],
                                            audio_buffer.num_frames()),
                     dc_levels);

    ArrayView<const int, 2> num_frames_since_activity2 =
        estimator.GetNumFramesSinceActivity();
    EXPECT_THAT(std::vector<int>(num_frames_since_activity2.begin(),
                                 num_frames_since_activity2.end()),
                testing::Each(0));

    constexpr int kNumFramesToAnalyze = 10;
    for (int k = 0; k < kNumFramesToAnalyze; ++k) {
      PopulateAudioBuffer(sign * kSampleValueNoActivity, audio_buffer);
      estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                              audio_buffer.num_frames()),
                       ArrayView<const float>(audio_buffer.channels_const()[1],
                                              audio_buffer.num_frames()),
                       dc_levels);
      ArrayView<const int, 2> num_frames_since_activity =
          estimator.GetNumFramesSinceActivity();
      EXPECT_THAT(std::vector<int>(num_frames_since_activity.begin(),
                                   num_frames_since_activity.end()),
                  testing::Each(k + 1));
    }
  }
}

TEST_P(SaturationDetectorParametrizedTest,
       VerifySaturationDecectionForNonSaturatingLevels) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float dc_level = std::get<2>(GetParam());

  const std::array<float, 2> dc_levels = {dc_level, dc_level};
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);

  constexpr float kSampleValueNoSaturation = kThresholdForSaturatedAudio - 2.0f;

  for (int sign = -1; sign <= 1; sign += 2) {
    SaturationEstimator estimator(
        /*num_samples_per_channel=*/sample_rate_hz / 100);
    PopulateAudioBuffer(sign * kSampleValueNoSaturation, audio_buffer);

    constexpr int kNumFramesToAnalyze = 10;
    for (int k = 0; k < kNumFramesToAnalyze; ++k) {
      estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                              audio_buffer.num_frames()),
                       ArrayView<const float>(audio_buffer.channels_const()[1],
                                              audio_buffer.num_frames()),
                       dc_levels);
      ArrayView<const float, 2> saturation_factors =
          estimator.GetSaturationFactors();
      EXPECT_THAT(std::vector<float>(saturation_factors.begin(),
                                     saturation_factors.end()),
                  testing::Each(0.0f));
    }
  }
}

TEST_P(SaturationDetectorParametrizedTest,
       VerifySaturationDetectionForSaturatingLevels) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float dc_level = std::get<2>(GetParam());

  const std::array<float, 2> dc_levels = {dc_level, dc_level};
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);

  constexpr float kSampleValueSaturation = kThresholdForSaturatedAudio + 2.0f;
  for (int sign = -1; sign <= 1; sign += 2) {
    SaturationEstimator estimator(
        /*num_samples_per_channel=*/sample_rate_hz / 100);
    PopulateAudioBuffer(sign * kSampleValueSaturation, audio_buffer);

    constexpr int kNumFramesToAnalyze = 10;
    std::vector<float> previous_factors(estimator.GetSaturationFactors().size(),
                                        0.0f);
    for (int k = 0; k < kNumFramesToAnalyze; ++k) {
      estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                              audio_buffer.num_frames()),
                       ArrayView<const float>(audio_buffer.channels_const()[1],
                                              audio_buffer.num_frames()),
                       dc_levels);
      ArrayView<const float, 2> saturation_factors =
          estimator.GetSaturationFactors();
      EXPECT_THAT(std::vector<float>(saturation_factors.begin(),
                                     saturation_factors.end()),
                  testing::Each(testing::Gt(0.0f)));
      EXPECT_THAT(std::vector<float>(saturation_factors.begin(),
                                     saturation_factors.end()),
                  testing::Pointwise(testing::Gt(), previous_factors));
      std::copy(saturation_factors.begin(), saturation_factors.end(),
                previous_factors.begin());
    }
  }
}

TEST_P(SaturationDetectorParametrizedTest,
       VerifySaturationFactorComputationForSaturatingLevels) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float dc_level = std::get<2>(GetParam());

  const std::array<float, 2> dc_levels = {dc_level, dc_level};
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);

  constexpr float kSampleValueSaturation = kThresholdForSaturatedAudio + 2.0f;
  for (int sign = -1; sign <= 1; sign += 2) {
    SaturationEstimator estimator(
        /*num_samples_per_channel=*/sample_rate_hz / 100);
    PopulateAudioBuffer(sign * kSampleValueSaturation, audio_buffer);

    constexpr int kNumFramesToAnalyze = 100;
    for (int k = 0; k < kNumFramesToAnalyze; ++k) {
      estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                              audio_buffer.num_frames()),
                       ArrayView<const float>(audio_buffer.channels_const()[1],
                                              audio_buffer.num_frames()),
                       dc_levels);
    }
    ArrayView<const float, 2> saturation_factors =
        estimator.GetSaturationFactors();
    EXPECT_THAT(std::vector<float>(saturation_factors.begin(),
                                   saturation_factors.end()),
                testing::Each(testing::Gt(0.99f)));
  }
}

TEST_P(SaturationDetectorParametrizedTest, VerifyDecayingSaturationFactor) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float dc_level = std::get<2>(GetParam());

  const std::array<float, 2> dc_levels = {dc_level, dc_level};
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);

  constexpr float kSampleValueNoSaturation = kThresholdForSaturatedAudio - 2.0f;
  constexpr float kSampleValueSaturation = kThresholdForSaturatedAudio + 2.0f;
  for (int sign = -1; sign <= 1; sign += 2) {
    SaturationEstimator estimator(
        /*num_samples_per_channel=*/sample_rate_hz / 100);
    std::vector<float> previous_factors(estimator.GetSaturationFactors().size(),
                                        0.0f);

    PopulateAudioBuffer(sign * kSampleValueSaturation, audio_buffer);
    estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                            audio_buffer.num_frames()),
                     ArrayView<const float>(audio_buffer.channels_const()[1],
                                            audio_buffer.num_frames()),
                     dc_levels);
    ArrayView<const float, 2> saturation_factors =
        estimator.GetSaturationFactors();
    EXPECT_THAT(std::vector<float>(saturation_factors.begin(),
                                   saturation_factors.end()),
                testing::Each(testing::Gt(0.0f)));
    std::copy(saturation_factors.begin(), saturation_factors.end(),
              previous_factors.begin());

    PopulateAudioBuffer(sign * kSampleValueNoSaturation, audio_buffer);
    constexpr int kNumFramesToAnalyze = 10;
    for (int k = 0; k < kNumFramesToAnalyze; ++k) {
      estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                              audio_buffer.num_frames()),
                       ArrayView<const float>(audio_buffer.channels_const()[1],
                                              audio_buffer.num_frames()),
                       dc_levels);
      saturation_factors = estimator.GetSaturationFactors();
      EXPECT_THAT(std::vector<float>(saturation_factors.begin(),
                                     saturation_factors.end()),
                  testing::Pointwise(testing::Lt(), previous_factors));
      std::copy(saturation_factors.begin(), saturation_factors.end(),
                previous_factors.begin());
    }
  }
}

}  // namespace webrtc
