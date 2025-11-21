/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef MODULES_AUDIO_PROCESSING_STEREO_REMIXER_AUDIO_CONTENT_ANALYZER_H_
#define MODULES_AUDIO_PROCESSING_STEREO_REMIXER_AUDIO_CONTENT_ANALYZER_H_

#include <stddef.h>

#include <array>
#include <vector>

#include "api/array_view.h"
#include "modules/audio_processing/stereo_remixer/dc_levels_estimator.h"
#include "modules/audio_processing/stereo_remixer/energy_estimator.h"
#include "modules/audio_processing/stereo_remixer/saturation_estimator.h"

namespace webrtc {

class AudioContentAnalyzer {
 public:
  explicit AudioContentAnalyzer(size_t num_samples_per_channel);
  AudioContentAnalyzer(const AudioContentAnalyzer&) = delete;
  AudioContentAnalyzer& operator=(const AudioContentAnalyzer&) = delete;

  bool Analyze(ArrayView<const float> channel0,
               ArrayView<const float> channel1);

  ArrayView<const float, 2> GetChannelEnergies() const {
    return energy_estimator_.GetChannelEnergies();
  }

  ArrayView<const int, 2> GetNumFramesSinceActivity() const {
    return saturation_estimator_.GetNumFramesSinceActivity();
  }

  ArrayView<const float, 2> GetSaturationFactors() const {
    return saturation_estimator_.GetSaturationFactors();
  }

 private:
  DcLevelsEstimator dc_levels_estimator_;
  AverageEnergyEstimator energy_estimator_;
  SaturationEstimator saturation_estimator_;
  int num_frames_analyzed_;
};

}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_STEREO_REMIXER_AUDIO_CONTENT_ANALYZER_H_
