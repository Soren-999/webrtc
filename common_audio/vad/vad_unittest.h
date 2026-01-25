/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef COMMON_AUDIO_VAD_VAD_UNITTEST_H_
#define COMMON_AUDIO_VAD_VAD_UNITTEST_H_

#include <stddef.h>  // size_t

#include <array>

#include "base/containers/auto_spanification_helper.h"
#include "test/gtest.h"

namespace webrtc {
namespace test {

// Modes we support
const auto kModes = std::to_array<int>({0, 1, 2, 3});
const size_t kModesSize =
    base::SpanificationSizeofForStdArray(kModes) / sizeof(kModes[0]);

// Rates we support.
const auto kRates = std::to_array<int>({
    8000,
    12000,
    16000,
    24000,
    32000,
    48000,
});
const size_t kRatesSize =
    base::SpanificationSizeofForStdArray(kRates) / sizeof(kRates[0]);

// Frame lengths we support.
const size_t kMaxFrameLength = 1440;
const auto kFrameLengths = std::to_array<size_t>({
    80,
    120,
    160,
    240,
    320,
    480,
    640,
    960,
    kMaxFrameLength,
});
const size_t kFrameLengthsSize =
    base::SpanificationSizeofForStdArray(kFrameLengths) /
    sizeof(kFrameLengths[0]);

}  // namespace test
}  // namespace webrtc

class VadTest : public ::testing::Test {
 protected:
  VadTest();
  void SetUp() override;
  void TearDown() override;

  // Returns true if the rate and frame length combination is valid.
  bool ValidRatesAndFrameLengths(int rate, size_t frame_length);
};

#endif  // COMMON_AUDIO_VAD_VAD_UNITTEST_H_
