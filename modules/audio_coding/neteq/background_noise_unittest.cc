/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

// Unit tests for BackgroundNoise class.

#include "modules/audio_coding/neteq/background_noise.h"

#include <cstddef>
#include <cstdint>
#include <random>

#include "modules/audio_coding/neteq/audio_multi_vector.h"
#include "modules/audio_coding/neteq/tools/input_audio_file.h"
#include "test/gtest.h"
#include "test/testsupport/file_utils.h"

namespace webrtc {

TEST(BackgroundNoise, CreateAndDestroy) {
  size_t channels = 1;
  BackgroundNoise bgn(channels);
}

class BackgroundNoiseTest : public ::testing::Test {
 protected:
  BackgroundNoiseTest() : bgn_(1) {}

  void SetUp() override {
    // Reset to a known state before each test.
    bgn_.Reset();
  }

  void TrainModelWithNoise() {
    constexpr size_t kUpdateLength = 256;
    constexpr size_t kNoiseSamplesToTrain = 32000;
    AudioMultiVector sync_buffer(1, kUpdateLength);
    test::InputAudioFile input_audio(
        test::ResourcePath("audio_coding/testfile32kHz", "pcm"), 32000);
    bool updated = false;
    for (size_t i = 0; i < kNoiseSamplesToTrain / kUpdateLength; ++i) {
      ASSERT_TRUE(input_audio.Read(kUpdateLength, &sync_buffer[0][0]));
      if (bgn_.Update(sync_buffer)) {
        updated = true;
      }
    }
    ASSERT_TRUE(updated);
    ASSERT_TRUE(bgn_.initialized());
  }

  static void GeneratePseudoRandomVector(int16_t* vector,
                                         size_t size,
                                         unsigned int seed) {
    std::mt19937 gen(seed);
    std::normal_distribution<double> dist(0.0, 8000.0);

    for (size_t i = 0; i < size; ++i) {
      double scaled_val = dist(gen);
      vector[i] = static_cast<int16_t>(
          std::max(-32768.0, std::min(32767.0, scaled_val)));
    }
  }

  BackgroundNoise bgn_;
};

TEST_F(BackgroundNoiseTest, InitValues) {
  EXPECT_EQ(bgn_.Energy(0), 2500);
  EXPECT_EQ(bgn_.MuteFactor(0), 0);
  EXPECT_EQ(bgn_.Scale(0), 20000);
  EXPECT_EQ(bgn_.ScaleShift(0), 24);
  const int16_t* filter = bgn_.Filter(0);
  EXPECT_EQ(filter[0], 4096);
  for (size_t i = 1; i <= BackgroundNoise::kMaxLpcOrder; ++i) {
    EXPECT_EQ(filter[i], 0);
  }
  const int16_t* filter_state = bgn_.FilterState(0);
  for (size_t i = 0; i < BackgroundNoise::kMaxLpcOrder; ++i) {
    EXPECT_EQ(filter_state[i], 0);
  }
}

TEST_F(BackgroundNoiseTest, SetAndGetMuteFactor) {
  bgn_.SetMuteFactor(0, 16384);  // 1.0 in Q14
  EXPECT_EQ(bgn_.MuteFactor(0), 16384);
}

TEST_F(BackgroundNoiseTest, FilterState) {
  int16_t new_state[BackgroundNoise::kMaxLpcOrder];
  for (size_t i = 0; i < BackgroundNoise::kMaxLpcOrder; ++i) {
    new_state[i] = static_cast<int16_t>(i + 1);
  }
  bgn_.SetFilterState(0, new_state);
  const int16_t* filter_state = bgn_.FilterState(0);
  for (size_t i = 0; i < BackgroundNoise::kMaxLpcOrder; ++i) {
    EXPECT_EQ(filter_state[i], static_cast<int16_t>(i + 1));
  }
}

// Basic test for multi-channel.
TEST(BackgroundNoiseMultiChannel, CreateAndAccess) {
  size_t channels = 2;
  BackgroundNoise bgn(channels);

  // Check initial values for both channels.
  for (size_t i = 0; i < channels; ++i) {
    EXPECT_EQ(bgn.Energy(i), 2500);
    EXPECT_EQ(bgn.MuteFactor(i), 0);
  }

  // Modify one channel and check that the other is not affected.
  bgn.SetMuteFactor(0, 1000);
  EXPECT_EQ(bgn.MuteFactor(0), 1000);
  EXPECT_EQ(bgn.MuteFactor(1), 0);
}

TEST_F(BackgroundNoiseTest, UpdateWithNoise) {
  TrainModelWithNoise();
  // Check that energy has been updated (should be non-default).
  EXPECT_NE(bgn_.Energy(0), 2500);
}

TEST_F(BackgroundNoiseTest, NoUpdateOnSpeech) {
  TrainModelWithNoise();

  // Save the state after training.
  const int32_t initial_energy = bgn_.Energy(0);
  int16_t initial_filter[BackgroundNoise::kMaxLpcOrder + 1];
  memcpy(initial_filter, bgn_.Filter(0), sizeof(initial_filter));

  constexpr size_t kUpdateLength = 256;
  constexpr size_t kSpeechSamples = 32000;  // 1 second of speech
  AudioMultiVector sync_buffer(1, kUpdateLength);
  test::InputAudioFile speech_audio(
      test::ResourcePath("audio_coding/testfile32kHz", "pcm"), 32000);

  // Seek to the speech part of the file.
  ASSERT_TRUE(speech_audio.Seek(35200));  // Seek 1.1 seconds * 32000 samples/s

  for (size_t i = 0; i < kSpeechSamples / kUpdateLength; ++i) {
    ASSERT_TRUE(speech_audio.Read(kUpdateLength, &sync_buffer[0][0]));
    EXPECT_FALSE(bgn_.Update(sync_buffer));
  }

  // Check that the model state has not changed.
  EXPECT_EQ(bgn_.Energy(0), initial_energy);
  const int16_t* current_filter = bgn_.Filter(0);
  for (size_t i = 0; i <= BackgroundNoise::kMaxLpcOrder; ++i) {
    EXPECT_EQ(current_filter[i], initial_filter[i]);
  }
}

TEST_F(BackgroundNoiseTest, GenerateBackgroundNoise) {
  TrainModelWithNoise();

  // Now, generate background noise.
  constexpr size_t kNumSamples = 750;
  int16_t random_vector[kNumSamples];
  int16_t output_buffer[kNumSamples];

  GeneratePseudoRandomVector(random_vector, kNumSamples, 42);

  bgn_.SetMuteFactor(0, 16384);  // Set mute factor to 1.0
  bgn_.GenerateBackgroundNoise(random_vector, 0, 0, false, kNumSamples,
                               output_buffer);

  // Basic check: Output should have energy greater than zero.
  int64_t output_energy = 0;
  for (size_t i = 0; i < kNumSamples; ++i) {
    output_energy += static_cast<int64_t>(output_buffer[i]) * output_buffer[i];
  }
  EXPECT_GT(output_energy, 0);
}

TEST_F(BackgroundNoiseTest, MuteFactor) {
  TrainModelWithNoise();

  // Now, generate background noise.
  constexpr size_t kNumSamples =
      750;  // Increased sample size for stable energy
  int16_t random_vector[kNumSamples];
  int16_t output_buffer_ref[kNumSamples];
  int16_t output_buffer_muted[kNumSamples];

  GeneratePseudoRandomVector(random_vector, kNumSamples, 42);

  // Save current filter state.
  int16_t filter_state[BackgroundNoise::kMaxLpcOrder];
  memcpy(filter_state, bgn_.FilterState(0), sizeof(filter_state));

  // Generate reference noise with default mute factor (1.0).
  bgn_.SetMuteFactor(0, 16384);
  bgn_.GenerateBackgroundNoise(random_vector, 0, 0, false, kNumSamples,
                               output_buffer_ref);

  // Restore filter state and set mute factor to 0.5.
  bgn_.SetFilterState(0, filter_state);
  bgn_.SetMuteFactor(0, 8192);
  bgn_.GenerateBackgroundNoise(random_vector, 0, 0, false, kNumSamples,
                               output_buffer_muted);

  // Compare energies.
  int64_t energy_ref = 0;
  int64_t energy_muted = 0;
  for (size_t i = 0; i < kNumSamples; ++i) {
    energy_ref +=
        static_cast<int64_t>(output_buffer_ref[i]) * output_buffer_ref[i];
    energy_muted +=
        static_cast<int64_t>(output_buffer_muted[i]) * output_buffer_muted[i];
  }
  energy_ref /= kNumSamples;
  energy_muted /= kNumSamples;

  EXPECT_GT(energy_ref, 0);
  // Muted energy should be around 1/4 of the reference energy.
  EXPECT_NEAR(energy_muted, energy_ref / 4.0,
              energy_ref / 10.0);  // Tolerance 10%
}

}  // namespace webrtc
