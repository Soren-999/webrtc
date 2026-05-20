/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef COMMON_AUDIO_THIRD_PARTY_OOURA_FFT_SIZE_256_OOURA_FFT4G_AVX2_H_
#define COMMON_AUDIO_THIRD_PARTY_OOURA_FFT_SIZE_256_OOURA_FFT4G_AVX2_H_

#include <stddef.h>

#include "rtc_base/system/arch.h"

#if defined(WEBRTC_ARCH_X86_FAMILY)

namespace webrtc {

// AVX2 drop-in replacement for the (anonymous-namespace) scalar `cftbsub` in
// fft4g.cc. Semantically equivalent: given the cos/sin table `w` produced by
// `WebRtc_rdft`'s initialisation pass and a length-`n` interleaved
// complex array `a`, performs the same in-place backward radix-4/radix-2
// butterfly cascade.
//
// `n` must be a power of two and >= 2 (same constraint as the scalar
// helper). For `n > 8` the caller must ensure `w` has been initialised
// (e.g. by a prior `WebRtc_rdft` call with the same `n`).
void cftbsub_AVX2(size_t n, float* a, float* w);

// AVX2 drop-in replacement for the (anonymous-namespace) scalar `cftfsub`
// in fft4g.cc -- the forward complex FFT cascade. Same `n` / `w`
// constraints as `cftbsub_AVX2`.
void cftfsub_AVX2(size_t n, float* a, float* w);

// AVX2 drop-in replacements for the (anonymous-namespace) scalar
// `rftfsub` / `rftbsub` in fft4g.cc. These are the real-FFT post/pre-twist
// passes invoked by `WebRtc_rdft`. `c` is the cosine sub-table that lives
// at `w + n/4` after `WebRtc_rdft`'s table initialisation. `nc` must match
// the value `WebRtc_rdft` would use (>= n/4). `n` must be a power of two
// and >= 4.
void rftfsub_AVX2(size_t n, float* a, size_t nc, float* c);
void rftbsub_AVX2(size_t n, float* a, size_t nc, float* c);

}  // namespace webrtc

#endif  // WEBRTC_ARCH_X86_FAMILY

#endif  // COMMON_AUDIO_THIRD_PARTY_OOURA_FFT_SIZE_256_OOURA_FFT4G_AVX2_H_
