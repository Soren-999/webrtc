/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "modules/audio_processing/stereo_remixer/energy_estimator.h"

#include <algorithm>
#include <tuple>

#include "modules/audio_processing/test/audio_buffer_tools.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

float GetChannelSampleAmplitude(int channel) {
  return channel;
}

void PopulateAudioBuffer(float dc_level, AudioBuffer& audio_buffer) {
  for (int channel = 0; channel < static_cast<int>(audio_buffer.num_channels());
       ++channel) {
    ArrayView<float> channel_data(&audio_buffer.channels()[channel][0],
                                  audio_buffer.num_frames());
    for (int k = 0; k < static_cast<int>(channel_data.size()); ++k) {
      channel_data[k] =
          GetChannelSampleAmplitude(channel) * (k % 2 == 0 ? 1 : -1) + dc_level;
    }
  }
}

void VerifyEnergyValues(const std::vector<float>& energies,
                        int num_samples_per_channel) {
  for (int channel = 0; channel < static_cast<int>(energies.size());
       ++channel) {
    constexpr int kTolerance = 1;
    const float expected_amplitude = GetChannelSampleAmplitude(channel);
    EXPECT_NEAR(
        energies[channel],
        expected_amplitude * expected_amplitude * num_samples_per_channel,
        kTolerance);
  }
}

}  // namespace

class AverageEnergyEstimatorParametrizedTest
    : public ::testing::Test,
      public ::testing::WithParamInterface<std::tuple<int, int, float>> {};

INSTANTIATE_TEST_SUITE_P(
    MultiParameters,
    AverageEnergyEstimatorParametrizedTest,
    ::testing::Combine(::testing::Values(2),
                       ::testing::Values(16000, 32000, 48000),
                       ::testing::Values(0.0f, -5.1f, 10.7f)));

TEST_P(AverageEnergyEstimatorParametrizedTest, VerifyEstimates) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());
  const float dc_level = std::get<2>(GetParam());
  AverageEnergyEstimator estimator;
  const std::array<float, 2> dc_levels = {dc_level, dc_level};
  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);
  PopulateAudioBuffer(dc_level, audio_buffer);

  constexpr int kNumFramesToAnalyze = 1000;
  for (int k = 0; k < kNumFramesToAnalyze; ++k) {
    estimator.Update(ArrayView<const float>(audio_buffer.channels_const()[0],
                                            audio_buffer.num_frames()),
                     ArrayView<const float>(audio_buffer.channels_const()[1],
                                            audio_buffer.num_frames()),
                     dc_levels);
  }

  ArrayView<const float, 2> energies = estimator.GetChannelEnergies();
  EXPECT_EQ(energies.size(), static_cast<size_t>(num_channels));
  std::vector<float> energies_vec(energies.begin(), energies.end());
  VerifyEnergyValues(energies_vec, audio_buffer.num_frames());
}

}  // namespace webrtc
