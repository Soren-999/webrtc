/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef MODULES_AUDIO_PROCESSING_STEREO_REMIXER_DC_LEVELS_ESTIMATOR_H_
#define MODULES_AUDIO_PROCESSING_STEREO_REMIXER_DC_LEVELS_ESTIMATOR_H_

#include <stddef.h>

#include <array>
#include <vector>

#include "api/array_view.h"

namespace webrtc {

class DcLevelsEstimator {
 public:
  explicit DcLevelsEstimator(size_t num_samples_per_channel);
  DcLevelsEstimator(const DcLevelsEstimator&) = delete;
  DcLevelsEstimator& operator=(const DcLevelsEstimator&) = delete;

  void Update(ArrayView<const float> channel0, ArrayView<const float> channel1);

  ArrayView<const float, 2> GetLevels() const { return dc_levels_; }

 private:
  const float one_by_num_samples_per_channel_;
  std::array<float, 2> dc_levels_;
};

}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_STEREO_REMIXER_DC_LEVELS_ESTIMATOR_H_
