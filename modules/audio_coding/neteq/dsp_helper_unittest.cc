/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_coding/neteq/dsp_helper.h"

#include <cstdint>

#include "modules/audio_coding/neteq/audio_multi_vector.h"
#include "test/gtest.h"

namespace webrtc {

TEST(DspHelper, RampSignalArray) {
  static const int kLen = 100;
  int16_t input[kLen];
  int16_t output[kLen];
  // Fill input with 1000.
  for (int i = 0; i < kLen; ++i) {
    input[i] = 1000;
  }
  int start_factor = 0;
  // Ramp from 0 to 1 (in Q14) over the array. Note that `increment` is in Q20,
  // while the factor is in Q14, hence the shift by 6.
  int increment = (16384 << 6) / kLen;

  // Test first method.
  int stop_factor =
      DspHelper::RampSignal(input, kLen, start_factor, increment, output);
  EXPECT_EQ(16383, stop_factor);  // Almost reach 1 in Q14.
  for (int i = 0; i < kLen; ++i) {
    EXPECT_EQ(1000 * i / kLen, output[i]);
  }

  // Test second method. (Note that this modifies `input`.)
  stop_factor = DspHelper::RampSignal(input, kLen, start_factor, increment);
  EXPECT_EQ(16383, stop_factor);  // Almost reach 1 in Q14.
  for (int i = 0; i < kLen; ++i) {
    EXPECT_EQ(1000 * i / kLen, input[i]);
  }
}

TEST(DspHelper, RampSignalAudioMultiVector) {
  static const int kLen = 100;
  static const int kChannels = 5;
  AudioMultiVector input(kChannels, kLen * 3);
  // Fill input with 1000.
  for (int i = 0; i < kLen * 3; ++i) {
    for (int channel = 0; channel < kChannels; ++channel) {
      input[channel][i] = 1000;
    }
  }
  // We want to start ramping at `start_index` and keep ramping for `kLen`
  // samples.
  int start_index = kLen;
  int start_factor = 0;
  // Ramp from 0 to 1 (in Q14) in `kLen` samples. Note that `increment` is in
  // Q20, while the factor is in Q14, hence the shift by 6.
  int increment = (16384 << 6) / kLen;

  int stop_factor =
      DspHelper::RampSignal(&input, start_index, kLen, start_factor, increment);
  EXPECT_EQ(16383, stop_factor);  // Almost reach 1 in Q14.
  // Verify that the first `kLen` samples are left untouched.
  int i;
  for (i = 0; i < kLen; ++i) {
    for (int channel = 0; channel < kChannels; ++channel) {
      EXPECT_EQ(1000, input[channel][i]);
    }
  }
  // Verify that the next block of `kLen` samples are ramped.
  for (; i < 2 * kLen; ++i) {
    for (int channel = 0; channel < kChannels; ++channel) {
      EXPECT_EQ(1000 * (i - kLen) / kLen, input[channel][i]);
    }
  }
  // Verify the last `kLen` samples are left untouched.
  for (; i < 3 * kLen; ++i) {
    for (int channel = 0; channel < kChannels; ++channel) {
      EXPECT_EQ(1000, input[channel][i]);
    }
  }
}

TEST(DspHelper, PeakDetectionOOB) {
  // 118 represents the exact correlation buffer size at 48 kHz:
  // 2 * pad_length + kMaxCorrelationLength = 2 * 29 + 60 = 118.
  const size_t kLen = 118;
  // Allocate kLen + 1 elements (matching the fix in Merge) to ensure
  // PeakDetection has the extra element it expects when num_peaks == 1.
  int16_t data[kLen + 1];
  memset(data, 0, sizeof(data));

  // Force peak_index to be kLen - 1 (which is data_length - 2 after increment)
  data[kLen - 1] = 1000;

  size_t peak_index[1] = {0};
  int16_t peak_value[1] = {0};

  // This call should be SAFE now because we allocated kLen + 1 elements
  DspHelper::PeakDetection(data, kLen, 1, 6, peak_index, peak_value);

  // Verify that the boundary parabolic fit math executed correctly.
  // peak_index[0] is in full sample rate domain: 117 * 2 * 6 = 1404.
  EXPECT_EQ(1404u, peak_index[0]);
  EXPECT_EQ(1000, peak_value[0]);
}

}  // namespace webrtc
