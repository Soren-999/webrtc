/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef MODULES_AUDIO_PROCESSING_STEREO_REMIXER_REMIXING_LOGIC_H_
#define MODULES_AUDIO_PROCESSING_STEREO_REMIXER_REMIXING_LOGIC_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "api/array_view.h"
#include "modules/audio_processing/stereo_remixer/channel_content_remixer.h"

namespace webrtc {

enum class StereoChannelPowerComparison {
  kChannelPowersAreSimilar,
  kChannel0IsSomewhatStronger,
  kChannel1IsSomewhatStronger,
  kChannel0IsMuchStronger,
  kChannel1IsMuchStronger,
};

StereoMixingVariant SelectStereoChannelMixing(
    StereoMixingVariant previous_mixing,
    ArrayView<const float, 2> average_energies,
    ArrayView<const int, 2> num_frames_since_activity,
    ArrayView<const float, 2> saturation_factors);

StereoChannelPowerComparison CompareStereoChannelStrengths(
    ArrayView<const float, 2> average_energies);

}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_STEREO_REMIXER_REMIXING_LOGIC_H_
