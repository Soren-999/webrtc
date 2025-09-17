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

#include "modules/audio_coding/neteq/audio_multi_vector.h"
#include "modules/audio_coding/neteq/tools/input_audio_file.h"
#include "rtc_base/numerics/safe_conversions.h"
#include "test/gtest.h"
#include "test/testsupport/file_utils.h"

namespace webrtc {

TEST(BackgroundNoise, CreateAndDestroy) {
  size_t channels = 1;
  BackgroundNoise bgn(channels);
}

class BackgroundNoiseTest : public ::testing::Test {
 protected:
  BackgroundNoiseTest()
      : bgn_(1),
        input_audio_(test::ResourcePath("audio_coding/testfile32kHz", "pcm"),
                     32000) {}

  void SetUp() override {
    // Reset to a known state before each test.
    bgn_.Reset();
  }

  static void GeneratePseudoRandomVector(int16_t* vector,
                                         size_t size,
                                         unsigned int seed) {
    srand(seed);
    // Fill random_vector with pseudo-random data approximately N(0, 8000^2).
    // Summing 12 uniform random numbers from [-0.5, 0.5] approximates a
    // Normal(0, 1) distribution. We scale and shift this to get the desired
    // range.
    for (size_t i = 0; i < size; ++i) {
      int32_t sum = 0;
      for (int j = 0; j < 12; ++j) {
        sum += rand();
      }
      // Scale to roughly -32768 to 32767, then scale by 8000/32768
      double normal_approx =
          (static_cast<double>(sum) / RAND_MAX - 6.0);  // Approx N(0, 1)
      double scaled_val = normal_approx * 8000.0;

      // Clamp to int16_t range
      vector[i] = static_cast<int16_t>(
          std::max(-32768.0, std::min(32767.0, scaled_val)));
    }
  }

  BackgroundNoise bgn_;
  test::InputAudioFile input_audio_;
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

TEST_F(BackgroundNoiseTest, Energy) {
  bgn_.SetMuteFactor(0, 16384);  // 0.5 in Q14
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
  constexpr size_t kUpdateLength = 256;
  constexpr size_t kNoiseSamples = 32000;
  AudioMultiVector sync_buffer(1, kUpdateLength);
  bool updated = false;

  for (size_t i = 0; i < kNoiseSamples / kUpdateLength; ++i) {
    ASSERT_TRUE(input_audio_.Read(kUpdateLength, &sync_buffer[0][0]));
    if (bgn_.Update(sync_buffer)) {
      updated = true;
    }
  }

  EXPECT_TRUE(updated);
  EXPECT_NE(bgn_.Energy(0), 2500);
  EXPECT_TRUE(bgn_.initialized());
}

TEST_F(BackgroundNoiseTest, GenerateBackgroundNoise) {
  // First, train the BGN model with noise data.
  constexpr size_t kUpdateLength = 256;
  constexpr size_t kNoiseSamplesToTrain = 32000;
  AudioMultiVector sync_buffer(1, kUpdateLength);
  bool updated = false;
  for (size_t i = 0; i < kNoiseSamplesToTrain / kUpdateLength; ++i) {
    ASSERT_TRUE(input_audio_.Read(kUpdateLength, &sync_buffer[0][0]));
    if (bgn_.Update(sync_buffer)) {
      updated = true;
    }
  }
  ASSERT_TRUE(updated);
  ASSERT_TRUE(bgn_.initialized());

  // Now, generate background noise.
  constexpr size_t kNumSamples = 750;
  int16_t random_vector[kNumSamples];
  int16_t output_buffer[kNumSamples];

  GeneratePseudoRandomVector(random_vector, kNumSamples, 42);

  bgn_.SetMuteFactor(0, 16384);  // Set mute factor to 1.0
  bgn_.GenerateBackgroundNoise(random_vector, 0, 0, false, kNumSamples,
                               output_buffer);

  // Basic check: Output should not be all zeros.
  bool all_zeros = true;
  for (size_t i = 0; i < kNumSamples; ++i) {
    if (output_buffer[i] != 0) {
      all_zeros = false;
      break;
    }
  }
  EXPECT_FALSE(all_zeros);
}

TEST_F(BackgroundNoiseTest, MuteFactor) {
  // First, train the BGN model with noise data.
  constexpr size_t kUpdateLength = 256;
  constexpr size_t kNoiseSamplesToTrain = 32000;
  AudioMultiVector sync_buffer(1, kUpdateLength);
  for (size_t i = 0; i < kNoiseSamplesToTrain / kUpdateLength; ++i) {
    ASSERT_TRUE(input_audio_.Read(kUpdateLength, &sync_buffer[0][0]));
    bgn_.Update(sync_buffer);
  }
  ASSERT_TRUE(bgn_.initialized());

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
