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
// [B,A] = butter(2,100/24000,'high')
constexpr std::array<CascadedBiQuadFilter::BiQuadCoefficients, 2>
    kPostFilterCoefficients48kHz = {
        {{{5.213252e-01f, 1.012404e+00f, 5.213252e-01f},
          {1.174464e+00f, 3.851636e-01f}},
         {{1.000000e+00f, 1.683974e+00f, 1.000000e+00f},
          {1.252046e+00f, 7.057138e-01f}}}};

ArrayView<const CascadedBiQuadFilter::BiQuadCoefficients> ChooseCoefficients(
    int sample_rate_hz) {
  switch (sample_rate_hz) {
    case 16000:
      // fallthrough
    case 32000:
      return {};
    case 48000:
      return ArrayView<const CascadedBiQuadFilter::BiQuadCoefficients>(
          kPostFilterCoefficients48kHz);
    default:
      RTC_DCHECK_NOTREACHED();
  }
  RTC_DCHECK_NOTREACHED();
  return {};
}

}  // namespace

PostFilter::PostFilter(int sample_rate_hz, size_t num_channels)
    : sample_rate_hz_(sample_rate_hz) {
  filters_.resize(num_channels);
  ArrayView<const CascadedBiQuadFilter::BiQuadCoefficients> coefficients =
      ChooseCoefficients(sample_rate_hz_);
  if (coefficients.empty()) {
    bypass_ = true;
    return;
  }

  bypass_ = false;
  for (size_t k = 0; k < filters_.size(); ++k) {
    filters_[k].reset(new CascadedBiQuadFilter(coefficients));
  }
}

PostFilter::~PostFilter() = default;

void PostFilter::Process(AudioBuffer* audio) {
  RTC_DCHECK(audio);
  if (bypass_) {
    return;
  }

  RTC_DCHECK_EQ(filters_.size(), audio->num_channels());
  for (size_t k = 0; k < audio->num_channels(); ++k) {
    ArrayView<float> channel_data =
        ArrayView<float>(&audio->channels()[k][0], audio->num_frames());
    filters_[k]->Process(channel_data);
  }
}
}  // namespace webrtc
