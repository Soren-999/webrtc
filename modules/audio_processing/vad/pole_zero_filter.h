/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_AUDIO_PROCESSING_VAD_POLE_ZERO_FILTER_H_
#define MODULES_AUDIO_PROCESSING_VAD_POLE_ZERO_FILTER_H_

#include <stddef.h>
#include <stdint.h>

#include <array>

#include "base/containers/span.h"

namespace webrtc {

class PoleZeroFilter {
 public:
  ~PoleZeroFilter() {}

  static PoleZeroFilter* Create(
      const float* numerator_coefficients,
      size_t order_numerator,
      base::span<const float> denominator_coefficients,
      size_t order_denominator);

  int Filter(base::span<const int16_t> in,
             size_t num_input_samples,
             base::span<float> output);

 private:
  PoleZeroFilter(const float* numerator_coefficients,
                 size_t order_numerator,
                 const float* denominator_coefficients,
                 size_t order_denominator);

  static const int kMaxFilterOrder = 24;

  std::array<int16_t, kMaxFilterOrder * 2> past_input_;
  std::array<float, kMaxFilterOrder * 2> past_output_;

  std::array<float, kMaxFilterOrder + 1> numerator_coefficients_;
  std::array<float, kMaxFilterOrder + 1> denominator_coefficients_;

  size_t order_numerator_;
  size_t order_denominator_;
  size_t highest_order_;
};

}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_VAD_POLE_ZERO_FILTER_H_
