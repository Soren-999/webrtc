/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "modules/audio_processing/stereo_remixer/remixing_logic.h"

#include <algorithm>
#include <tuple>

#include "modules/audio_processing/test/audio_buffer_tools.h"
#include "test/gtest.h"

namespace webrtc {
namespace {}  // namespace

TEST(StereoMixingSelectionLogicTest, CompareStereoChannelStrengths) {
  const float kEnergies1[] = {1.0f, 1.0f};
  EXPECT_EQ(StereoChannelPowerComparison::kChannelPowersAreSimilar,
            CompareStereoChannelStrengths(kEnergies1));
  const float kEnergies2[] = {3.1f, 1.0f};
  EXPECT_EQ(StereoChannelPowerComparison::kChannel0IsSomewhatStronger,
            CompareStereoChannelStrengths(kEnergies2));
  const float kEnergies3[] = {1.0f, 3.1f};
  EXPECT_EQ(StereoChannelPowerComparison::kChannel1IsSomewhatStronger,
            CompareStereoChannelStrengths(kEnergies3));
  const float kEnergies4[] = {10.1f, 1.0f};
  EXPECT_EQ(StereoChannelPowerComparison::kChannel0IsMuchStronger,
            CompareStereoChannelStrengths(kEnergies4));
  const float kEnergies5[] = {1.0f, 10.1f};
  EXPECT_EQ(StereoChannelPowerComparison::kChannel1IsMuchStronger,
            CompareStereoChannelStrengths(kEnergies5));
}

TEST(StereoMixingSelectionLogicTest, SelectStereoChannelMixing) {
  // Inactive channel tests.
  const float kAverageEnergies1[] = {1.0f, 1.0f};
  const int kNumFramesSinceActivity1[] = {101, 0};
  const float kSaturation1[] = {0.0f, 0.0f};
  EXPECT_EQ(StereoMixingVariant::kUseChannel1,
            SelectStereoChannelMixing(StereoMixingVariant::kUseBothChannels,
                                      kAverageEnergies1,
                                      kNumFramesSinceActivity1, kSaturation1));
  const int kNumFramesSinceActivity2[] = {0, 101};
  EXPECT_EQ(StereoMixingVariant::kUseChannel0,
            SelectStereoChannelMixing(StereoMixingVariant::kUseBothChannels,
                                      kAverageEnergies1,
                                      kNumFramesSinceActivity2, kSaturation1));

  // Saturation tests.
  const float kAverageEnergies2[] = {5.0f, 1.0f};
  const int kNumFramesSinceActivity3[] = {0, 0};
  const float kSaturation2[] = {0.5f, 0.1f};
  EXPECT_EQ(StereoMixingVariant::kUseChannel1,
            SelectStereoChannelMixing(StereoMixingVariant::kUseBothChannels,
                                      kAverageEnergies2,
                                      kNumFramesSinceActivity3, kSaturation2));
  const float kAverageEnergies3[] = {1.0f, 5.0f};
  const float kSaturation3[] = {0.1f, 0.5f};
  EXPECT_EQ(StereoMixingVariant::kUseChannel0,
            SelectStereoChannelMixing(StereoMixingVariant::kUseBothChannels,
                                      kAverageEnergies3,
                                      kNumFramesSinceActivity3, kSaturation3));

  // Power difference tests.
  const float kAverageEnergies4[] = {15.0f, 1.0f};
  EXPECT_EQ(StereoMixingVariant::kUseBothChannels,
            SelectStereoChannelMixing(StereoMixingVariant::kUseBothChannels,
                                      kAverageEnergies4,
                                      kNumFramesSinceActivity3, kSaturation1));
  const float kAverageEnergies5[] = {17.0f, 1.0f};
  EXPECT_EQ(StereoMixingVariant::kUseChannel0,
            SelectStereoChannelMixing(StereoMixingVariant::kUseBothChannels,
                                      kAverageEnergies5,
                                      kNumFramesSinceActivity3, kSaturation1));
  const float kAverageEnergies6[] = {1.0f, 17.0f};
  EXPECT_EQ(StereoMixingVariant::kUseChannel1,
            SelectStereoChannelMixing(StereoMixingVariant::kUseBothChannels,
                                      kAverageEnergies6,
                                      kNumFramesSinceActivity3, kSaturation1));
}

}  // namespace webrtc
