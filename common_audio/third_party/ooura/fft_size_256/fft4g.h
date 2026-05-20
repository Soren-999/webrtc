/*
 *  Copyright (c) 2018 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the ../../../LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef COMMON_AUDIO_THIRD_PARTY_OOURA_FFT_SIZE_256_FFT4G_H_
#define COMMON_AUDIO_THIRD_PARTY_OOURA_FFT_SIZE_256_FFT4G_H_

#include <stddef.h>

namespace webrtc {

// Refer to fft4g.c for documentation.
void WebRtc_rdft(size_t n, int isgn, float* a, size_t* ip, float* w);

// Runtime selection between the scalar Ooura implementation and the AVX2
// implementation used inside `WebRtc_rdft`. Intended for power/perf A/B
// experiments. The selection is process-wide and applies to subsequent calls.
//
// Resolution order on the first call to `WebRtc_rdft`:
//   1. If `WebRtc_rdft_SetUseAvx2` has been called explicitly, that value
//      wins.
//   2. Otherwise, if the environment variable `WEBRTC_RDFT_DISABLE_AVX2` is
//      set to a non-empty value other than "0", AVX2 is disabled.
//   3. Otherwise, AVX2 is enabled iff the host CPU supports it.
//
// On non-x86 builds these are no-ops / always return false.
void WebRtc_rdft_SetUseAvx2(bool enabled);
bool WebRtc_rdft_GetUseAvx2();

}  // namespace webrtc

#endif  // COMMON_AUDIO_THIRD_PARTY_OOURA_FFT_SIZE_256_FFT4G_H_
