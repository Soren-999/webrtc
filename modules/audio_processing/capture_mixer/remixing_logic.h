/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef MODULES_AUDIO_PROCESSING_CAPTURE_MIXER_REMIXING_LOGIC_H_
#define MODULES_AUDIO_PROCESSING_CAPTURE_MIXER_REMIXING_LOGIC_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "api/array_view.h"
#include "modules/audio_processing/capture_mixer/channel_content_remixer.h"

namespace webrtc {

// Selects the most appropriate stereo channel mixing variant based on the
// current audio content analysis.
// `previous_mixing` is the mixing variant used for the previous frame.
// `average_energies` contains the estimated average energies of the two
// channels. `num_frames_since_activity` contains the number of frames since the
// last detected activity for each channel. `saturation_factors` contains the
// estimated saturation factors for the two channels.
StereoMixingVariant SelectStereoChannelMixing(
    StereoMixingVariant previous_mixing,
    ArrayView<const float, 2> average_energies,
    ArrayView<const int, 2> num_frames_since_activity,
    ArrayView<const float, 2> saturation_factors);

}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_CAPTURE_MIXER_REMIXING_LOGIC_H_
