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

#include <math.h>

#include <algorithm>
#include <limits>

#include "api/array_view.h"
#include "rtc_base/checks.h"

namespace webrtc {

namespace {

bool IsStrongerThan(float threshold,
                    float average_energy_0,
                    float average_energy_1) {
  return average_energy_0 > threshold * average_energy_1;
}

}  // namespace

StereoChannelPowerComparison CompareStereoChannelStrengths(
    ArrayView<const float, 2> average_energies) {
  constexpr float kMuchStrongerThreshold = 10.0f;
  if (IsStrongerThan(kMuchStrongerThreshold, average_energies[0],
                     average_energies[1])) {
    return StereoChannelPowerComparison::kChannel0IsMuchStronger;
  }

  if (IsStrongerThan(kMuchStrongerThreshold, average_energies[1],
                     average_energies[0])) {
    return StereoChannelPowerComparison::kChannel1IsMuchStronger;
  }

  constexpr float kSomewhatStrongerThreshold = 3.0f;
  if (IsStrongerThan(kSomewhatStrongerThreshold, average_energies[0],
                     average_energies[1])) {
    return StereoChannelPowerComparison::kChannel0IsSomewhatStronger;
  }

  if (IsStrongerThan(kSomewhatStrongerThreshold, average_energies[1],
                     average_energies[0])) {
    return StereoChannelPowerComparison::kChannel1IsSomewhatStronger;
  }

  return StereoChannelPowerComparison::kChannelPowersAreSimilar;
}

StereoMixingVariant SelectStereoChannelMixing(
    StereoMixingVariant previous_mixing,
    ArrayView<const float, 2> average_energies,
    ArrayView<const int, 2> num_frames_since_activity,
    ArrayView<const float, 2> saturation_factors) {
  // If there has not been any activity in a channel for 1 second, but there has
  // been activity in the other channel, switch to use the channel with
  // activity.
  constexpr int kInactivityThresholdFrames = 100;  // 1 second for 100fps.
  const bool channel0_inactive =
      num_frames_since_activity[0] > kInactivityThresholdFrames;
  const bool channel1_inactive =
      num_frames_since_activity[1] > kInactivityThresholdFrames;

  if (channel0_inactive && !channel1_inactive) {
    return StereoMixingVariant::kUseChannel1;
  }
  if (channel1_inactive && !channel0_inactive) {
    return StereoMixingVariant::kUseChannel0;
  }

  const float& energy0 = average_energies[0];
  const float& energy1 = average_energies[1];
  const float& sat0 = saturation_factors[0];
  const float& sat1 = saturation_factors[1];

  // If the power difference is half-large, but the higher-powered signal is
  // significantly saturated, then only use the lowered power signal.(
  // half-large means 6 dB, significantly saturated means a saturation factor
  // that is more than double the factor of the other channel)
  constexpr float kHalfLargePowerDifference = 4.0f;  // 6dB
  if (energy0 > kHalfLargePowerDifference * energy1 && sat0 > 2 * sat1) {
    return StereoMixingVariant::kUseChannel1;
  }
  if (energy1 > kHalfLargePowerDifference * energy0 && sat1 > 2 * sat0) {
    return StereoMixingVariant::kUseChannel0;
  }

  // Use both channels unless the power difference is very different
  // (very-different means: 12 dB)
  constexpr float kVeryDifferentPowerDifference = 16.0f;  // 12dB
  if (energy0 < kVeryDifferentPowerDifference * energy1 &&
      energy1 < kVeryDifferentPowerDifference * energy0) {
    return StereoMixingVariant::kUseBothChannels;
  }

  // Use the higher powered signal.
  return energy0 > energy1 ? StereoMixingVariant::kUseChannel0
                           : StereoMixingVariant::kUseChannel1;
}

}  // namespace webrtc
