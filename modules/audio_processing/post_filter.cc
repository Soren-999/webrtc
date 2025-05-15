/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_processing/post_filter.h"

#include <array>
#include <cstddef>
#include <vector>

#include "api/array_view.h"
#include "modules/audio_processing/audio_buffer.h"
#include "modules/audio_processing/utility/cascaded_biquad_filter.h"
#include "rtc_base/checks.h"

namespace webrtc {

namespace {

// sos = signal.iirdesign(
//    17000 * 2 / 48000, 19500 * 2 / 48000,
//    0.5, 20, ftype='cheby2', output="sos")
constexpr std::array<CascadedBiQuadFilter::BiQuadCoefficients, 2>
    kPostFilterCoefficients48kHz = {{
        {{5.21325187e-01f, 1.01240369e+00f, 5.21325187e-01f},
         {1.17446448e+00f, 3.85163642e-01f}},
        {{1.00000000e+00f, 1.68397422e+00f, 1.00000000e+00f},
         {1.25204644e+00f, 7.05713768e-01f}},
    }};
}  // namespace

std::unique_ptr<PostFilter> PostFilter::CreateIfNeeded(int sample_rate_hz,
                                                       size_t num_channels) {
  if (sample_rate_hz != 48000) {
    return nullptr;
  }

  return std::unique_ptr<PostFilter>(
      new PostFilter(kPostFilterCoefficients48kHz, num_channels));
}

PostFilter::PostFilter(
    ArrayView<const CascadedBiQuadFilter::BiQuadCoefficients> coefficients,
    size_t num_channels) {
  RTC_DCHECK(!coefficients.empty());

  filters_.resize(num_channels);
  for (size_t k = 0; k < filters_.size(); ++k) {
    filters_[k].reset(new CascadedBiQuadFilter(coefficients));
  }
}

void PostFilter::Process(AudioBuffer* audio) {
  RTC_DCHECK(audio);
  RTC_DCHECK_EQ(filters_.size(), audio->num_channels());
  for (size_t k = 0; k < audio->num_channels(); ++k) {
    ArrayView<float> channel_data =
        ArrayView<float>(&audio->channels()[k][0], audio->num_frames());
    filters_[k]->Process(channel_data);
  }
}
}  // namespace webrtc
