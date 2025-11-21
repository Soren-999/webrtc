/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef MODULES_AUDIO_PROCESSING_STEREO_REMIXER_SATURATION_ESTIMATOR_H_
#define MODULES_AUDIO_PROCESSING_STEREO_REMIXER_SATURATION_ESTIMATOR_H_

#include <stddef.h>

#include <array>
#include <vector>

#include "api/array_view.h"

namespace webrtc {

class SaturationEstimator {
 public:
  explicit SaturationEstimator(size_t num_samples_per_channel);
  SaturationEstimator(const SaturationEstimator&) = delete;
  SaturationEstimator& operator=(const SaturationEstimator&) = delete;

  void Update(ArrayView<const float> channel0,
              ArrayView<const float> channel1,
              ArrayView<const float, 2> dc_levels);

  ArrayView<const int, 2> GetNumFramesSinceActivity() const {
    return num_frames_since_activity_;
  }

  ArrayView<const float, 2> GetSaturationFactors() const {
    return saturation_factors_;
  }

 private:
  const float one_by_num_samples_per_channel_;
  std::array<int, 2> num_frames_since_activity_;
  std::array<float, 2> saturation_factors_;
};

}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_STEREO_REMIXER_SATURATION_ESTIMATOR_H_
