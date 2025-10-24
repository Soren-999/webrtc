/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_AUDIO_PROCESSING_QMF_THREE_BAND_FILTER_BANK_H_
#define MODULES_AUDIO_PROCESSING_QMF_THREE_BAND_FILTER_BANK_H_

#include <array>
#include <vector>

#include "api/array_view.h"
#include "common_audio/channel_buffer.h"
#include "common_audio/resampler/push_sinc_resampler.h"

namespace webrtc {

class QmfThreeBandFilterBank {
 public:
  static const int kNumBands = 3;
  static const int kFullBandSize = 480;
  static const int kSplitBandSize =
      QmfThreeBandFilterBank::kFullBandSize / QmfThreeBandFilterBank::kNumBands;

  QmfThreeBandFilterBank();
  QmfThreeBandFilterBank(const QmfThreeBandFilterBank&) = delete;
  QmfThreeBandFilterBank& operator=(const QmfThreeBandFilterBank&) = delete;

  void Analysis(ArrayView<const float, kFullBandSize> fullband_48khz,
                ArrayView<const ArrayView<float>, kNumBands> bands_16khz);
  void Synthesis(ArrayView<const ArrayView<float>, kNumBands> bands_16khz,
                 ArrayView<float, kFullBandSize> fullband_48khz);

 private:
  struct QmfState {
    QmfState();
    QmfState(const QmfState&) = delete;
    QmfState& operator=(const QmfState&) = delete;

    std::array<float, 6> state_1;
    std::array<float, 6> state_2;
  };

  QmfState analysis_64_to_32;
  QmfState analysis_lower_32_to_16;
  QmfState analysis_upper_32_to_16;
  PushSincResampler resampler_48khz_to_64khz_;
  QmfState synthesis_32_to_64;
  QmfState synthesis_lower_16_to_32;
  QmfState synthesis_upper_16_to_32;
  PushSincResampler resampler_64khz_to_48khz_;
};

}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_QMF_THREE_BAND_FILTER_BANK_H_
