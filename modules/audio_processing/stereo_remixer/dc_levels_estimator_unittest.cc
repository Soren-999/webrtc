/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "modules/audio_processing/stereo_remixer/dc_levels_estimator.h"

#include <math.h>

#include <algorithm>
#include <tuple>

#include "modules/audio_processing/test/audio_buffer_tools.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

void PopulateAudioBuffer(float dc_level,
                         int& generated_sample_counter,
                         AudioBuffer& audio_buffer) {
  for (int channel = 0; channel < static_cast<int>(audio_buffer.num_channels());
       ++channel) {
    ArrayView<float> channel_data(&audio_buffer.channels()[channel][0],
                                  audio_buffer.num_frames());

    constexpr int kNumFramesPerSecond = 100;
    const float sample_rate_hz =
        audio_buffer.num_frames() * kNumFramesPerSecond;
    for (int k = 0; k < static_cast<int>(channel_data.size()); ++k) {
      ++generated_sample_counter;
      constexpr float kPi = 3.141592f;
      constexpr float kApmlitudeScaling = 1000.0f;
      constexpr float kFrequencyScalingHz = 100.0f;

      channel_data[k] = channel * kApmlitudeScaling *
                            sin(2 * kPi * channel * kFrequencyScalingHz *
                                generated_sample_counter / sample_rate_hz) +
                        dc_level;
    }
  }
}

}  // namespace

class DcLevelsEstimatorParametrizedTest
    : public ::testing::Test,
      public ::testing::WithParamInterface<std::tuple<int, int, float>> {};

INSTANTIATE_TEST_SUITE_P(
    MultiParameters,
    DcLevelsEstimatorParametrizedTest,
    ::testing::Combine(::testing::Values(2),
                       ::testing::Values(16000, 32000, 48000),
                       ::testing::Values(0.0f, -5.1f, 10.7f, 200.0f)));

TEST(DcLevelsEstimatorTest, CorrectNumberOfChannels) {
  {
    DcLevelsEstimator estimator(48000 / 100);
    EXPECT_EQ(estimator.GetLevels().size(), 2u);
  }

  {
    DcLevelsEstimator estimator(48000 / 100);
    EXPECT_EQ(estimator.GetLevels().size(), 2u);
  }
}

TEST_P(DcLevelsEstimatorParametrizedTest, VerifyEstimates) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float true_dc_level = std::get<2>(GetParam());

  DcLevelsEstimator estimator(sample_rate_hz / 100);
  int generated_sample_counter = 0;
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);
  PopulateAudioBuffer(true_dc_level, generated_sample_counter, audio_buffer);

  for (int i = 0; i < 200; ++i) {
    estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                            audio_buffer.num_frames()),
                     ArrayView<const float>(audio_buffer.channels_const()[1],
                                            audio_buffer.num_frames()));
  }

  ArrayView<const float> levels = estimator.GetLevels();

  for (const float level : levels) {
    EXPECT_NEAR(level, true_dc_level,
                std::max(fabs(true_dc_level) * 0.01f, 0.01f));
  }
}

}  // namespace webrtc
