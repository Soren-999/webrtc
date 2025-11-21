/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "modules/audio_processing/stereo_remixer/audio_content_analyzer.h"

#include <algorithm>
#include <tuple>

#include "api/array_view.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

float GetChannelSampleAmplitude(int channel) {
  return channel;
}

void PopulateAudioBuffer(AudioBuffer& audio_buffer) {
  for (int channel = 0; channel < static_cast<int>(audio_buffer.num_channels());
       ++channel) {
    ArrayView<float> channel_data(&audio_buffer.channels()[channel][0],
                                  audio_buffer.num_frames());
    for (int k = 0; k < static_cast<int>(channel_data.size()); ++k) {
      channel_data[k] =
          GetChannelSampleAmplitude(channel) * (k % 2 == 0 ? 1 : -1);
    }
  }
}

}  // namespace

class AudioContentAnalyzerParametrizedTest
    : public ::testing::Test,
      public ::testing::WithParamInterface<std::tuple<int, int>> {};

INSTANTIATE_TEST_SUITE_P(
    MultiParameters,
    AudioContentAnalyzerParametrizedTest,
    ::testing::Combine(::testing::Values(2),
                       ::testing::Values(16000, 32000, 48000)));

TEST_P(AudioContentAnalyzerParametrizedTest, VerifyEstimates) {
  const size_t num_channels = std::get<0>(GetParam());
  const int sample_rate_hz = std::get<1>(GetParam());

  AudioContentAnalyzer analyzer(sample_rate_hz / 100);
  EXPECT_EQ(analyzer.GetChannelEnergies().size(), num_channels);
  EXPECT_EQ(analyzer.GetNumFramesSinceActivity().size(), num_channels);
  EXPECT_EQ(analyzer.GetSaturationFactors().size(), num_channels);

  AudioBuffer audio_buffer(sample_rate_hz, num_channels, sample_rate_hz,
                           num_channels, sample_rate_hz);
  PopulateAudioBuffer(audio_buffer);

  bool reliable_estimates =
      analyzer.Analyze(ArrayView<const float>(audio_buffer.channels_const()[0],
                                              audio_buffer.num_frames()),
                       ArrayView<const float>(audio_buffer.channels_const()[1],
                                              audio_buffer.num_frames()));
  EXPECT_FALSE(reliable_estimates);

  constexpr int kNumFramesToAnalyze = 2000;
  for (int k = 0; k < kNumFramesToAnalyze; ++k) {
    reliable_estimates = analyzer.Analyze(
        ArrayView<const float>(audio_buffer.channels_const()[0],
                               audio_buffer.num_frames()),
        ArrayView<const float>(audio_buffer.channels_const()[1],
                               audio_buffer.num_frames()));
    EXPECT_EQ(analyzer.GetChannelEnergies().size(), num_channels);
    EXPECT_EQ(analyzer.GetNumFramesSinceActivity().size(), num_channels);
    EXPECT_EQ(analyzer.GetSaturationFactors().size(), num_channels);
  }
  EXPECT_TRUE(reliable_estimates);
}

}  // namespace webrtc
