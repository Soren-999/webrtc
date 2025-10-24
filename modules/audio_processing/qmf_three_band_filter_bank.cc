/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_processing/qmf_three_band_filter_bank.h"

#include <array>
#include <vector>

#include "api/array_view.h"
#include "common_audio/channel_buffer.h"
#include "common_audio/resampler/push_sinc_resampler.h"
#include "common_audio/signal_processing/include/signal_processing_library.h"
#include "rtc_base/checks.h"

namespace webrtc {
namespace {
constexpr int k16kHzSize = 160;
constexpr int k32kHzSize = 320;
constexpr int k48kHzSize = 480;
constexpr int k64kHzSize = 640;

// Maximum number of samples in a low/high-band frame.
enum {
  kMaxBandFrameLength = 320  // 10 ms at 64 kHz.
};

// QMF filter coefficients.
constexpr std::array<float, 3> kAllPassFilter1 = {0.0979309082f, 0.5643005371f,
                                                  0.8737335205f};
constexpr std::array<float, 3> kAllPassFilter2 = {
    0.32551574707f, 0.74862670898f, 0.96145629882f};

void AllPassQMF(ArrayView<float> in_data,
                ArrayView<float> out_data,
                ArrayView<const float, 3> filter_coefficients,
                ArrayView<float, 6> filter_state) {
  const int data_length = static_cast<int>(in_data.size());
  const float c0 = filter_coefficients[0];
  const float c1 = filter_coefficients[1];
  const float c2 = filter_coefficients[2];
  out_data[0] = filter_state[0] + c0 * (in_data[0] - filter_state[1]);

  for (int k = 1; k < data_length; k++) {
    out_data[k] = in_data[k - 1] + c0 * (in_data[k] - out_data[k - 1]);
  }

  filter_state[0] = in_data[data_length - 1];
  filter_state[1] = out_data[data_length - 1];

  in_data[0] = filter_state[2] + c1 * (out_data[0] - filter_state[3]);
  for (int k = 1; k < data_length; k++) {
    in_data[k] = out_data[k - 1] + c1 * (out_data[k] - in_data[k - 1]);
  }

  filter_state[2] = out_data[data_length - 1];
  filter_state[3] = in_data[data_length - 1];

  out_data[0] = filter_state[4] + c2 * (in_data[0] - filter_state[5]);
  for (int k = 1; k < data_length; k++) {
    out_data[k] = in_data[k - 1] + c2 * (in_data[k] - out_data[k - 1]);
  }
  filter_state[4] = in_data[data_length - 1];
  filter_state[5] = out_data[data_length - 1];
}

void AnalysisQMF(ArrayView<const float> in_data,
                 ArrayView<float> low_band,
                 ArrayView<float> high_band,
                 ArrayView<float, 6> filter_state1,
                 ArrayView<float, 6> filter_state2) {
  std::array<float, kMaxBandFrameLength> half_in;
  std::array<float, kMaxBandFrameLength> filter1;
  std::array<float, kMaxBandFrameLength> filter2;
  const size_t band_length = in_data.size() / 2;
  RTC_DCHECK_EQ(0, in_data.size() % 2);
  RTC_DCHECK_LE(band_length, kMaxBandFrameLength);

  for (size_t i = 0; i < band_length; ++i) {
    half_in[i] = in_data[2 * i + 1];
  }
  AllPassQMF({half_in.data(), band_length}, filter1, kAllPassFilter1,
             filter_state1);

  for (size_t i = 0; i < band_length; ++i) {
    half_in[i] = in_data[2 * i];
  }
  AllPassQMF({half_in.data(), band_length}, filter2, kAllPassFilter2,
             filter_state2);

  if (low_band.size() > 0) {
    for (size_t i = 0; i < band_length; ++i) {
      low_band[i] = (filter1[i] + filter2[i]) * 0.5f;
    }
  }
  for (size_t i = 0; i < band_length; ++i) {
    high_band[i] = (filter1[i] - filter2[i]) * 0.5f;
  }
}

void SynthesisQMF(ArrayView<const float> low_band,
                  ArrayView<const float> high_band,
                  ArrayView<float> out_data,
                  ArrayView<float, 6> filter_state1,
                  ArrayView<float, 6> filter_state2) {
  std::array<float, kMaxBandFrameLength> half_in;
  std::array<float, kMaxBandFrameLength> filter;
  RTC_DCHECK_LE(high_band.size(), kMaxBandFrameLength);
  RTC_DCHECK_EQ(2 * high_band.size(), out_data.size());

  const size_t band_length = static_cast<int>(high_band.size());

  if (low_band.size() == 0) {
    for (size_t i = 0; i < band_length; ++i) {
      half_in[i] = high_band[i];
    }
  } else {
    for (size_t i = 0; i < band_length; ++i) {
      half_in[i] = low_band[i] + high_band[i];
    }
  }
  AllPassQMF({half_in.data(), band_length}, filter, kAllPassFilter2,
             filter_state1);

  for (size_t i = 0; i < band_length; ++i) {
    out_data[2 * i + 1] = filter[i];
  }

  if (low_band.size() == 0) {
    for (size_t i = 0; i < band_length; ++i) {
      half_in[i] = -high_band[i];
    }
  } else {
    for (size_t i = 0; i < band_length; ++i) {
      half_in[i] = low_band[i] - high_band[i];
    }
  }
  AllPassQMF({half_in.data(), band_length}, filter, kAllPassFilter1,
             filter_state2);

  for (size_t i = 0; i < band_length; ++i) {
    out_data[2 * i] = filter[i];
  }

  for (float& v : out_data) {
    v = v > -32768.0f ? (v < 32767.0f ? v : 32767.0f) : -32768.0f;
  }
}

}  // namespace

QmfThreeBandFilterBank::QmfThreeBandFilterBank()
    : resampler_48khz_to_64khz_(k48kHzSize, k64kHzSize),
      resampler_64khz_to_48khz_(k64kHzSize, k48kHzSize) {}

void QmfThreeBandFilterBank::Analysis(
    ArrayView<const float, kFullBandSize> fullband_48khz,
    ArrayView<const ArrayView<float>, kNumBands> bands_16khz) {
  RTC_DCHECK_EQ(fullband_48khz.size(), k48kHzSize);
  RTC_DCHECK_EQ(bands_16khz[0].size(), k16kHzSize);
  RTC_DCHECK_EQ(bands_16khz[1].size(), k16kHzSize);
  RTC_DCHECK_EQ(bands_16khz[2].size(), k16kHzSize);

  std::array<float, k64kHzSize> fullband_64khz;
  std::array<float, k32kHzSize> lower_32khz_band;
  std::array<float, k32kHzSize> upper_32khz_band;

  // Resample 48 kHz to 64 kHz.
  resampler_48khz_to_64khz_.Resample(
      fullband_48khz.data(), fullband_48khz.size(), fullband_64khz.data(),
      fullband_64khz.size());

  // Split into two 32 kHz bands where
  // -Band 0 contains the frequencies 0 to 16 kHz.
  // -Band 1 contains the frequencies 32 to 16 kHz (in a flipped manner).
  AnalysisQMF(fullband_64khz, lower_32khz_band, upper_32khz_band,
              analysis_64_to_32.state_1, analysis_64_to_32.state_2);

  // Split the lower 32 kHz band into two 16 kHz bands where
  // -Band 0 contains the frequencies 0 to 8 kHz.
  // -Band 1 contains the frequencies 16 to 8 kHz (in a flipped manner).
  AnalysisQMF(lower_32khz_band, bands_16khz[0], bands_16khz[1],
              analysis_lower_32_to_16.state_1, analysis_lower_32_to_16.state_2);

  // Split the upper 32 kHz band into two 16 kHz bands where
  // -Band 2 contains the frequencies 24 to 32 kHz (double-flipped).
  //  This band is discarded as it is known to contain zeros.
  // -Band 3 contains the frequencies 24 to 16 kHz (in a flipped manner).
  AnalysisQMF(upper_32khz_band, {nullptr, 0}, bands_16khz[2],
              analysis_upper_32_to_16.state_1, analysis_upper_32_to_16.state_2);
}

void QmfThreeBandFilterBank::Synthesis(
    ArrayView<const ArrayView<float>, kNumBands> bands_16khz,
    ArrayView<float, kFullBandSize> fullband_48khz) {
  RTC_DCHECK_EQ(fullband_48khz.size(), k48kHzSize);
  RTC_DCHECK_EQ(bands_16khz[0].size(), k16kHzSize);
  RTC_DCHECK_EQ(bands_16khz[1].size(), k16kHzSize);
  RTC_DCHECK_EQ(bands_16khz[2].size(), k16kHzSize);

  std::array<float, k64kHzSize> fullband_64khz;
  std::array<float, k32kHzSize> lower_32khz_band;
  std::array<float, k32kHzSize> upper_32khz_band;

  // Merge the 4 16 kHz bands into two 32 kHz bands.
  // Merge bands 0 and 1 into the lower 32 kHz band.
  SynthesisQMF(bands_16khz[0], bands_16khz[1], lower_32khz_band,
               synthesis_lower_16_to_32.state_1,
               synthesis_lower_16_to_32.state_2);

  // Merge band 3 (indexed with 2) together with band 2 (which is known to
  // contain zeros) into the upper 32 kHz band.
  SynthesisQMF({nullptr, 0}, bands_16khz[2], upper_32khz_band,
               synthesis_upper_16_to_32.state_1,
               synthesis_upper_16_to_32.state_2);

  // Merge the two 32 kHz bands into one 64 kHz band.
  SynthesisQMF(lower_32khz_band, upper_32khz_band, fullband_64khz,
               synthesis_32_to_64.state_1, synthesis_32_to_64.state_2);

  // Resample 64 kHz to 48 kHz.
  resampler_64khz_to_48khz_.Resample(
      fullband_64khz.data(), fullband_64khz.size(), fullband_48khz.data(),
      fullband_48khz.size());
}

QmfThreeBandFilterBank::QmfState::QmfState() {
  state_1.fill(0.0f);
  state_2.fill(0.0f);
}
}  // namespace webrtc
