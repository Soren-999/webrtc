/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

// AVX2 + FMA implementation of the Ooura 128-point FFT kernels used by
// `OouraFft`. Each function in this file is a behaviour-equivalent
// vectorisation of the corresponding `*_SSE2` routine in
// ooura_fft_sse2.cc, packing two SSE2 iterations into a single AVX2
// iteration:
//
//   * low 128-bit lane mirrors the iter at `j`,
//   * high 128-bit lane mirrors the iter at `j + 16` (cft1st) or the
//     analogous next-batch offset for the other kernels.
//
// Per-lane `_mm256_shuffle_ps` mirrors the SSE2 `_mm_shuffle_ps` exactly,
// so the math operates on lanes that are bit-identical to the SSE2 layout.
// FMA (`_mm256_fmadd_ps`) replaces the SSE2 add(mul, mul) twiddle patterns
// where it preserves the original operand ordering.
//
// Twiddle tables (`rdft_wk1r`, `rdft_wk1i`, `rdft_wk2r`, `rdft_wk2i`,
// `rdft_wk3r`, `rdft_wk3i`) are laid out so that 8 consecutive floats
// cover two SSE2 iterations, allowing direct `_mm256_loadu_ps` loads.
// They are only 16-byte aligned, so `loadu` is used; on AVX2-capable
// hardware unaligned 32-byte loads are free when they do not cross a
// cache line.

#include "common_audio/third_party/ooura/fft_size_128/ooura_fft.h"

#include "rtc_base/system/arch.h"

#if defined(WEBRTC_ARCH_X86_FAMILY)

#include <immintrin.h>

#include "common_audio/third_party/ooura/fft_size_128/ooura_fft_tables_common.h"
#include "common_audio/third_party/ooura/fft_size_128/ooura_fft_tables_neon_sse2.h"

namespace webrtc {

void cft1st_128_AVX2(float* a) {
  // (-1, +1, -1, +1) replicated per 128-bit lane — mirrors SSE2's
  // `k_swap_sign` mask used to fold the X3 swap-and-multiply.
  const __m256 mm_swap_sign =
      _mm256_setr_ps(-1.f, 1.f, -1.f, 1.f, -1.f, 1.f, -1.f, 1.f);

  // SSE2 iterates `j = 0..127 step 16`, `k2 = 0..28 step 4` for a total of
  // 8 trips. AVX2 packs two trips so we step `j += 32`, `k2 += 8` for 4
  // trips total.
  for (int k2 = 0, j = 0; j < 128; j += 32, k2 += 8) {
    // Load 32 floats with per-lane layout:
    //   a00v low  = a[j+0..3]    , a00v high = a[j+16..19]
    //   a04v low  = a[j+4..7]    , a04v high = a[j+20..23]
    //   a08v low  = a[j+8..11]   , a08v high = a[j+24..27]
    //   a12v low  = a[j+12..15]  , a12v high = a[j+28..31]
    __m256 a00v = _mm256_setr_m128(_mm_loadu_ps(&a[j + 0]),
                                   _mm_loadu_ps(&a[j + 16]));
    __m256 a04v = _mm256_setr_m128(_mm_loadu_ps(&a[j + 4]),
                                   _mm_loadu_ps(&a[j + 20]));
    __m256 a08v = _mm256_setr_m128(_mm_loadu_ps(&a[j + 8]),
                                   _mm_loadu_ps(&a[j + 24]));
    __m256 a12v = _mm256_setr_m128(_mm_loadu_ps(&a[j + 12]),
                                   _mm_loadu_ps(&a[j + 28]));

    // Per-lane reshuffle into SSE2's pair streams (mirrors the four
    // `_mm_shuffle_ps` calls in `cft1st_128_SSE2`):
    //   a01v = (pair0_A, pair0_B | pair0_C, pair0_D)
    //   a23v = (pair1_*) ...
    //   a45v = (pair2_*) ...
    //   a67v = (pair3_*) ...
    __m256 a01v = _mm256_shuffle_ps(a00v, a08v, _MM_SHUFFLE(1, 0, 1, 0));
    __m256 a23v = _mm256_shuffle_ps(a00v, a08v, _MM_SHUFFLE(3, 2, 3, 2));
    __m256 a45v = _mm256_shuffle_ps(a04v, a12v, _MM_SHUFFLE(1, 0, 1, 0));
    __m256 a67v = _mm256_shuffle_ps(a04v, a12v, _MM_SHUFFLE(3, 2, 3, 2));

    // Twiddles. 8 consecutive floats in the wk tables cover the two SSE2
    // iterations at `k2` and `k2 + 4`, so a single 256-bit unaligned load
    // is sufficient.
    const __m256 wk1rv = _mm256_loadu_ps(&rdft_wk1r[k2]);
    const __m256 wk1iv = _mm256_loadu_ps(&rdft_wk1i[k2]);
    const __m256 wk2rv = _mm256_loadu_ps(&rdft_wk2r[k2]);
    const __m256 wk2iv = _mm256_loadu_ps(&rdft_wk2i[k2]);
    const __m256 wk3rv = _mm256_loadu_ps(&rdft_wk3r[k2]);
    const __m256 wk3iv = _mm256_loadu_ps(&rdft_wk3i[k2]);

    __m256 x0v = _mm256_add_ps(a01v, a23v);
    const __m256 x1v = _mm256_sub_ps(a01v, a23v);
    const __m256 x2v = _mm256_add_ps(a45v, a67v);
    const __m256 x3v = _mm256_sub_ps(a45v, a67v);

    a01v = _mm256_add_ps(x0v, x2v);                       // new pair0 outputs
    x0v = _mm256_sub_ps(x0v, x2v);
    __m256 x0w = _mm256_shuffle_ps(x0v, x0v, _MM_SHUFFLE(2, 3, 0, 1));
    // a45v = wk2rv * x0v + wk2iv * x0w  (sign alternation baked into wk2iv).
    a45v = _mm256_fmadd_ps(wk2rv, x0v, _mm256_mul_ps(wk2iv, x0w));

    {
      const __m256 x3w = _mm256_shuffle_ps(x3v, x3v, _MM_SHUFFLE(2, 3, 0, 1));
      const __m256 x3s = _mm256_mul_ps(mm_swap_sign, x3w);
      x0v = _mm256_add_ps(x1v, x3s);                      // X1 + iX3
      x0w = _mm256_shuffle_ps(x0v, x0v, _MM_SHUFFLE(2, 3, 0, 1));
      a23v = _mm256_fmadd_ps(wk1rv, x0v, _mm256_mul_ps(wk1iv, x0w));

      x0v = _mm256_sub_ps(x1v, x3s);                      // X1 - iX3
      x0w = _mm256_shuffle_ps(x0v, x0v, _MM_SHUFFLE(2, 3, 0, 1));
      a67v = _mm256_fmadd_ps(wk3rv, x0v, _mm256_mul_ps(wk3iv, x0w));
    }

    // Reinterleave the pair streams back into natural 8-float-per-group
    // order and store. Mirrors the SSE2 epilogue exactly, per lane.
    a00v = _mm256_shuffle_ps(a01v, a23v, _MM_SHUFFLE(1, 0, 1, 0));
    a04v = _mm256_shuffle_ps(a45v, a67v, _MM_SHUFFLE(1, 0, 1, 0));
    a08v = _mm256_shuffle_ps(a01v, a23v, _MM_SHUFFLE(3, 2, 3, 2));
    a12v = _mm256_shuffle_ps(a45v, a67v, _MM_SHUFFLE(3, 2, 3, 2));

    _mm_storeu_ps(&a[j + 0], _mm256_castps256_ps128(a00v));
    _mm_storeu_ps(&a[j + 4], _mm256_castps256_ps128(a04v));
    _mm_storeu_ps(&a[j + 8], _mm256_castps256_ps128(a08v));
    _mm_storeu_ps(&a[j + 12], _mm256_castps256_ps128(a12v));
    _mm_storeu_ps(&a[j + 16], _mm256_extractf128_ps(a00v, 1));
    _mm_storeu_ps(&a[j + 20], _mm256_extractf128_ps(a04v, 1));
    _mm_storeu_ps(&a[j + 24], _mm256_extractf128_ps(a08v, 1));
    _mm_storeu_ps(&a[j + 28], _mm256_extractf128_ps(a12v, 1));
  }
}

namespace {

// Per-AVX2-iteration loader for `cftmdl_128_AVX2`. Loads two
// consecutive complex pairs (4 floats) from `&a[base]` and from
// `&a[base + 2]` and packs them into a single `__m256` whose low lane
// holds the iter@j0 data and whose high lane holds the iter@j0+2 data.
inline __m256 LoadPair2(const float* a, int off) {
  const __m128 lo = _mm_castsi128_ps(
      _mm_loadl_epi64(reinterpret_cast<const __m128i*>(a + off)));
  const __m128 hi = _mm_castsi128_ps(
      _mm_loadl_epi64(reinterpret_cast<const __m128i*>(a + off + 2)));
  return _mm256_setr_m128(lo, hi);
}

// Per-AVX2-iteration storer for `cftmdl_128_AVX2`. Writes the lower
// 2 floats of each 128-bit lane to `&a[off]` (low lane → iter@j0) and
// `&a[off + 2]` (high lane → iter@j0+2).
inline void StorePair2(float* a, int off, __m256 v) {
  const __m128 lo = _mm256_castps256_ps128(v);
  const __m128 hi = _mm256_extractf128_ps(v, 1);
  _mm_storel_pi(reinterpret_cast<__m64*>(a + off), lo);
  _mm_storel_pi(reinterpret_cast<__m64*>(a + off + 2), hi);
}

}  // namespace

// Behaviour-equivalent AVX2 port of `cftmdl_128_SSE2`. Each SSE2
// iteration packs one complex pair from sub-band A (offset j0) and one
// from sub-band B (offset j0 + 32) into a single 128-bit register; this
// AVX2 version packs two SSE2 iterations into one AVX2 iteration so a
// single 256-bit register holds two (subA, subB) pair groups.
//
// Inner loops therefore step `j0 += 4` (was `+= 2`) and run 2 trips per
// block (was 4).
void cftmdl_128_AVX2(float* a) {
  const int l = 8;
  const __m256 mm_swap_sign =
      _mm256_setr_ps(-1.f, 1.f, -1.f, 1.f, -1.f, 1.f, -1.f, 1.f);

  // ---- First block: j0 = 0..l. No wk2/wk1/wk3 twiddles; wk1r baked in
  // for sub-band B's odd outputs only (`yy4`).
  {
    const __m256 wk1rv =
        _mm256_broadcast_ps(reinterpret_cast<const __m128*>(cftmdl_wk1r));

    for (int j0 = 0; j0 < l; j0 += 4) {
      const __m256 a_00 = LoadPair2(a, j0 + 0);
      const __m256 a_08 = LoadPair2(a, j0 + 8);
      const __m256 a_16 = LoadPair2(a, j0 + 16);
      const __m256 a_24 = LoadPair2(a, j0 + 24);
      const __m256 a_32 = LoadPair2(a, j0 + 32);
      const __m256 a_40 = LoadPair2(a, j0 + 40);
      const __m256 a_48 = LoadPair2(a, j0 + 48);
      const __m256 a_56 = LoadPair2(a, j0 + 56);

      // Per-lane (subA-pair | subB-pair) interleave.
      const __m256 a_00_32 =
          _mm256_shuffle_ps(a_00, a_32, _MM_SHUFFLE(1, 0, 1, 0));
      const __m256 a_08_40 =
          _mm256_shuffle_ps(a_08, a_40, _MM_SHUFFLE(1, 0, 1, 0));
      const __m256 a_16_48 =
          _mm256_shuffle_ps(a_16, a_48, _MM_SHUFFLE(1, 0, 1, 0));
      const __m256 a_24_56 =
          _mm256_shuffle_ps(a_24, a_56, _MM_SHUFFLE(1, 0, 1, 0));

      const __m256 x0 = _mm256_add_ps(a_00_32, a_08_40);
      const __m256 x1 = _mm256_sub_ps(a_00_32, a_08_40);
      const __m256 x2 = _mm256_add_ps(a_16_48, a_24_56);
      const __m256 x3 = _mm256_sub_ps(a_16_48, a_24_56);

      const __m256 xx0 = _mm256_add_ps(x0, x2);
      const __m256 xx1 = _mm256_sub_ps(x0, x2);

      const __m256 x3_swapped = _mm256_mul_ps(
          mm_swap_sign,
          _mm256_shuffle_ps(x3, x3, _MM_SHUFFLE(2, 3, 0, 1)));
      const __m256 x1_x3_add = _mm256_add_ps(x1, x3_swapped);
      const __m256 x1_x3_sub = _mm256_sub_ps(x1, x3_swapped);

      // wk1r-twiddled output for sub-band B (a[j0+40]).
      const __m256 yy0 =
          _mm256_shuffle_ps(x1_x3_add, x1_x3_sub, _MM_SHUFFLE(2, 2, 2, 2));
      const __m256 yy1 =
          _mm256_shuffle_ps(x1_x3_add, x1_x3_sub, _MM_SHUFFLE(3, 3, 3, 3));
      // yy3 = yy0 + mm_swap_sign * yy1  →  fmadd preserves operand order.
      const __m256 yy3 = _mm256_fmadd_ps(mm_swap_sign, yy1, yy0);
      const __m256 yy4 = _mm256_mul_ps(wk1rv, yy3);

      // Stores. The xx1 store to j0+48 reuses SSE2's "shuffle 2,3,2,3
      // then negate the first written float" trick to fold the
      // (x2i - x0i, x0r - x2r) twist required for sub-band B.
      StorePair2(a, j0 + 0, xx0);
      StorePair2(a, j0 + 32,
                 _mm256_shuffle_ps(xx0, xx0, _MM_SHUFFLE(3, 2, 3, 2)));

      StorePair2(a, j0 + 16, xx1);
      StorePair2(a, j0 + 48,
                 _mm256_shuffle_ps(xx1, xx1, _MM_SHUFFLE(2, 3, 2, 3)));
      a[j0 + 48] = -a[j0 + 48];
      a[j0 + 50] = -a[j0 + 50];

      StorePair2(a, j0 + 8, x1_x3_add);
      StorePair2(a, j0 + 24, x1_x3_sub);

      StorePair2(a, j0 + 40, yy4);
      StorePair2(a, j0 + 56,
                 _mm256_shuffle_ps(yy4, yy4, _MM_SHUFFLE(2, 3, 2, 3)));
    }
  }

  // ---- Second block: k = 64. Full wk1/wk2/wk3 twiddles. Twiddles are
  // hoisted out of the inner loop and broadcast lane-wise.
  {
    constexpr int k = 64;
    constexpr int k1 = 2;
    constexpr int k2 = 2 * k1;
    const __m256 wk2rv =
        _mm256_broadcast_ps(reinterpret_cast<const __m128*>(&rdft_wk2r[k2]));
    const __m256 wk2iv =
        _mm256_broadcast_ps(reinterpret_cast<const __m128*>(&rdft_wk2i[k2]));
    const __m256 wk1iv =
        _mm256_broadcast_ps(reinterpret_cast<const __m128*>(&rdft_wk1i[k2]));
    const __m256 wk3rv =
        _mm256_broadcast_ps(reinterpret_cast<const __m128*>(&rdft_wk3r[k2]));
    const __m256 wk3iv =
        _mm256_broadcast_ps(reinterpret_cast<const __m128*>(&rdft_wk3i[k2]));
    const __m256 wk1rv =
        _mm256_broadcast_ps(reinterpret_cast<const __m128*>(&rdft_wk1r[k2]));

    for (int j0 = k; j0 < l + k; j0 += 4) {
      const __m256 a_00 = LoadPair2(a, j0 + 0);
      const __m256 a_08 = LoadPair2(a, j0 + 8);
      const __m256 a_16 = LoadPair2(a, j0 + 16);
      const __m256 a_24 = LoadPair2(a, j0 + 24);
      const __m256 a_32 = LoadPair2(a, j0 + 32);
      const __m256 a_40 = LoadPair2(a, j0 + 40);
      const __m256 a_48 = LoadPair2(a, j0 + 48);
      const __m256 a_56 = LoadPair2(a, j0 + 56);

      const __m256 a_00_32 =
          _mm256_shuffle_ps(a_00, a_32, _MM_SHUFFLE(1, 0, 1, 0));
      const __m256 a_08_40 =
          _mm256_shuffle_ps(a_08, a_40, _MM_SHUFFLE(1, 0, 1, 0));
      const __m256 a_16_48 =
          _mm256_shuffle_ps(a_16, a_48, _MM_SHUFFLE(1, 0, 1, 0));
      const __m256 a_24_56 =
          _mm256_shuffle_ps(a_24, a_56, _MM_SHUFFLE(1, 0, 1, 0));

      const __m256 x0 = _mm256_add_ps(a_00_32, a_08_40);
      const __m256 x1 = _mm256_sub_ps(a_00_32, a_08_40);
      const __m256 x2 = _mm256_add_ps(a_16_48, a_24_56);
      const __m256 x3 = _mm256_sub_ps(a_16_48, a_24_56);

      const __m256 xx = _mm256_add_ps(x0, x2);
      const __m256 xx1 = _mm256_sub_ps(x0, x2);
      // xx4 = wk2rv * xx1 + wk2iv * swap(xx1)
      const __m256 xx4 = _mm256_fmadd_ps(
          wk2rv, xx1,
          _mm256_mul_ps(wk2iv,
                        _mm256_shuffle_ps(xx1, xx1, _MM_SHUFFLE(2, 3, 0, 1))));

      const __m256 x3_swapped = _mm256_mul_ps(
          mm_swap_sign,
          _mm256_shuffle_ps(x3, x3, _MM_SHUFFLE(2, 3, 0, 1)));
      const __m256 x1_x3_add = _mm256_add_ps(x1, x3_swapped);
      const __m256 x1_x3_sub = _mm256_sub_ps(x1, x3_swapped);

      // xx12 = wk1rv * x1_x3_add + wk1iv * swap(x1_x3_add)
      const __m256 xx12 = _mm256_fmadd_ps(
          wk1rv, x1_x3_add,
          _mm256_mul_ps(
              wk1iv,
              _mm256_shuffle_ps(x1_x3_add, x1_x3_add,
                                _MM_SHUFFLE(2, 3, 0, 1))));

      // xx22 = wk3rv * x1_x3_sub + wk3iv * swap(x1_x3_sub)
      const __m256 xx22 = _mm256_fmadd_ps(
          wk3rv, x1_x3_sub,
          _mm256_mul_ps(
              wk3iv,
              _mm256_shuffle_ps(x1_x3_sub, x1_x3_sub,
                                _MM_SHUFFLE(2, 3, 0, 1))));

      StorePair2(a, j0 + 0, xx);
      StorePair2(a, j0 + 32,
                 _mm256_shuffle_ps(xx, xx, _MM_SHUFFLE(3, 2, 3, 2)));

      StorePair2(a, j0 + 16, xx4);
      StorePair2(a, j0 + 48,
                 _mm256_shuffle_ps(xx4, xx4, _MM_SHUFFLE(3, 2, 3, 2)));

      StorePair2(a, j0 + 8, xx12);
      StorePair2(a, j0 + 40,
                 _mm256_shuffle_ps(xx12, xx12, _MM_SHUFFLE(3, 2, 3, 2)));

      StorePair2(a, j0 + 24, xx22);
      StorePair2(a, j0 + 56,
                 _mm256_shuffle_ps(xx22, xx22, _MM_SHUFFLE(3, 2, 3, 2)));
    }
  }
}

namespace {

// Materialise the (0.5, 0.5, ...) constant used by the rft pre-multiply
// step. Kept inline so the compiler folds it into the load stream.
inline __m256 HalfVec() {
  return _mm256_set1_ps(0.5f);
}

}  // namespace

// Behaviour-equivalent AVX2 port of `rftfsub_128_SSE2`. Processes 8
// complex pairs per AVX2 iteration (was 4 per SSE2 iteration); steps
// `j1 += 8`, `j2 += 16`. The condition `j2 + 15 < 64` admits 3 vector
// iterations; the remaining 7 pairs fall through to the scalar tail.
void rftfsub_128_AVX2(float* a) {
  const float* c = rdft_w + 32;
  const __m256 mm_half = HalfVec();

  int j1 = 1;
  int j2 = 2;
  for (; j2 + 15 < 64; j1 += 8, j2 += 16) {
    // c[j1..j1+7]  — 8 consecutive floats covering both lanes.
    const __m256 wki = _mm256_loadu_ps(&c[j1]);

    // c[k1-3..k1] for low lane (k1 = 32-j1) and c[k1-7..k1-4] for high
    // lane. SSE2 reads `c[29 - j1 .. 32 - j1]`; the high-lane offset is
    // four less in c-space, i.e. `c[25 - j1 .. 28 - j1]`.
    const __m128 c_k1_lo = _mm_loadu_ps(&c[29 - j1]);
    const __m128 c_k1_hi = _mm_loadu_ps(&c[25 - j1]);
    const __m256 c_k1 = _mm256_setr_m128(c_k1_lo, c_k1_hi);
    const __m256 wkrt = _mm256_sub_ps(mm_half, c_k1);
    // Per-lane reverse (mirrors SSE2's wkr ordering).
    const __m256 wkr = _mm256_shuffle_ps(wkrt, wkrt, _MM_SHUFFLE(0, 1, 2, 3));

    // a-data loads. Low lane processes j2..j2+7 / k2-7..k2; high lane
    // processes j2+8..j2+15 / (k2-15)..(k2-8). Layout mirrors SSE2 so
    // the per-lane shuffles below are identical.
    const __m256 a_j2_0 = _mm256_setr_m128(_mm_loadu_ps(&a[j2 + 0]),
                                           _mm_loadu_ps(&a[j2 + 8]));
    const __m256 a_j2_4 = _mm256_setr_m128(_mm_loadu_ps(&a[j2 + 4]),
                                           _mm_loadu_ps(&a[j2 + 12]));
    const __m256 a_k2_0 = _mm256_setr_m128(_mm_loadu_ps(&a[122 - j2]),
                                           _mm_loadu_ps(&a[114 - j2]));
    const __m256 a_k2_4 = _mm256_setr_m128(_mm_loadu_ps(&a[126 - j2]),
                                           _mm_loadu_ps(&a[118 - j2]));

    const __m256 a_j2_p0 =
        _mm256_shuffle_ps(a_j2_0, a_j2_4, _MM_SHUFFLE(2, 0, 2, 0));
    const __m256 a_j2_p1 =
        _mm256_shuffle_ps(a_j2_0, a_j2_4, _MM_SHUFFLE(3, 1, 3, 1));
    const __m256 a_k2_p0 =
        _mm256_shuffle_ps(a_k2_4, a_k2_0, _MM_SHUFFLE(0, 2, 0, 2));
    const __m256 a_k2_p1 =
        _mm256_shuffle_ps(a_k2_4, a_k2_0, _MM_SHUFFLE(1, 3, 1, 3));

    const __m256 xr = _mm256_sub_ps(a_j2_p0, a_k2_p0);
    const __m256 xi = _mm256_add_ps(a_j2_p1, a_k2_p1);
    // yr = wkr*xr - wki*xi  →  fmsub.
    const __m256 yr =
        _mm256_fmsub_ps(wkr, xr, _mm256_mul_ps(wki, xi));
    // yi = wkr*xi + wki*xr  →  fmadd.
    const __m256 yi =
        _mm256_fmadd_ps(wkr, xi, _mm256_mul_ps(wki, xr));

    const __m256 a_j2_p0n = _mm256_sub_ps(a_j2_p0, yr);
    const __m256 a_j2_p1n = _mm256_sub_ps(a_j2_p1, yi);
    const __m256 a_k2_p0n = _mm256_add_ps(a_k2_p0, yr);
    const __m256 a_k2_p1n = _mm256_sub_ps(a_k2_p1, yi);

    // Re-interleave per lane and store. Identical shuffles to SSE2.
    const __m256 a_j2_0n = _mm256_unpacklo_ps(a_j2_p0n, a_j2_p1n);
    const __m256 a_j2_4n = _mm256_unpackhi_ps(a_j2_p0n, a_j2_p1n);
    const __m256 a_k2_0nt = _mm256_unpackhi_ps(a_k2_p0n, a_k2_p1n);
    const __m256 a_k2_4nt = _mm256_unpacklo_ps(a_k2_p0n, a_k2_p1n);
    const __m256 a_k2_0n =
        _mm256_shuffle_ps(a_k2_0nt, a_k2_0nt, _MM_SHUFFLE(1, 0, 3, 2));
    const __m256 a_k2_4n =
        _mm256_shuffle_ps(a_k2_4nt, a_k2_4nt, _MM_SHUFFLE(1, 0, 3, 2));

    _mm_storeu_ps(&a[j2 + 0], _mm256_castps256_ps128(a_j2_0n));
    _mm_storeu_ps(&a[j2 + 4], _mm256_castps256_ps128(a_j2_4n));
    _mm_storeu_ps(&a[j2 + 8], _mm256_extractf128_ps(a_j2_0n, 1));
    _mm_storeu_ps(&a[j2 + 12], _mm256_extractf128_ps(a_j2_4n, 1));
    _mm_storeu_ps(&a[122 - j2], _mm256_castps256_ps128(a_k2_0n));
    _mm_storeu_ps(&a[126 - j2], _mm256_castps256_ps128(a_k2_4n));
    _mm_storeu_ps(&a[114 - j2], _mm256_extractf128_ps(a_k2_0n, 1));
    _mm_storeu_ps(&a[118 - j2], _mm256_extractf128_ps(a_k2_4n, 1));
  }
  // Scalar tail (7 pairs: j2 = 50, 52, ..., 62).
  for (; j2 < 64; j1 += 1, j2 += 2) {
    const int k2 = 128 - j2;
    const int k1 = 32 - j1;
    const float wkr = 0.5f - c[k1];
    const float wki = c[j1];
    const float xr = a[j2 + 0] - a[k2 + 0];
    const float xi = a[j2 + 1] + a[k2 + 1];
    const float yr = wkr * xr - wki * xi;
    const float yi = wkr * xi + wki * xr;
    a[j2 + 0] -= yr;
    a[j2 + 1] -= yi;
    a[k2 + 0] += yr;
    a[k2 + 1] -= yi;
  }
}

// Behaviour-equivalent AVX2 port of `rftbsub_128_SSE2`. Mirror of
// `rftfsub_128_AVX2` with the sign conventions of the inverse rdft:
//   yr = wkr*xr + wki*xi
//   yi = wkr*xi - wki*xr
//   a[j2+1] := yi - a[j2+1];   a[k2+1] := yi - a[k2+1]
// plus the `a[1] = -a[1]` and `a[65] = -a[65]` endpoints.
void rftbsub_128_AVX2(float* a) {
  const float* c = rdft_w + 32;
  const __m256 mm_half = HalfVec();

  a[1] = -a[1];

  int j1 = 1;
  int j2 = 2;
  for (; j2 + 15 < 64; j1 += 8, j2 += 16) {
    const __m256 wki = _mm256_loadu_ps(&c[j1]);

    const __m128 c_k1_lo = _mm_loadu_ps(&c[29 - j1]);
    const __m128 c_k1_hi = _mm_loadu_ps(&c[25 - j1]);
    const __m256 c_k1 = _mm256_setr_m128(c_k1_lo, c_k1_hi);
    const __m256 wkrt = _mm256_sub_ps(mm_half, c_k1);
    const __m256 wkr = _mm256_shuffle_ps(wkrt, wkrt, _MM_SHUFFLE(0, 1, 2, 3));

    const __m256 a_j2_0 = _mm256_setr_m128(_mm_loadu_ps(&a[j2 + 0]),
                                           _mm_loadu_ps(&a[j2 + 8]));
    const __m256 a_j2_4 = _mm256_setr_m128(_mm_loadu_ps(&a[j2 + 4]),
                                           _mm_loadu_ps(&a[j2 + 12]));
    const __m256 a_k2_0 = _mm256_setr_m128(_mm_loadu_ps(&a[122 - j2]),
                                           _mm_loadu_ps(&a[114 - j2]));
    const __m256 a_k2_4 = _mm256_setr_m128(_mm_loadu_ps(&a[126 - j2]),
                                           _mm_loadu_ps(&a[118 - j2]));

    const __m256 a_j2_p0 =
        _mm256_shuffle_ps(a_j2_0, a_j2_4, _MM_SHUFFLE(2, 0, 2, 0));
    const __m256 a_j2_p1 =
        _mm256_shuffle_ps(a_j2_0, a_j2_4, _MM_SHUFFLE(3, 1, 3, 1));
    const __m256 a_k2_p0 =
        _mm256_shuffle_ps(a_k2_4, a_k2_0, _MM_SHUFFLE(0, 2, 0, 2));
    const __m256 a_k2_p1 =
        _mm256_shuffle_ps(a_k2_4, a_k2_0, _MM_SHUFFLE(1, 3, 1, 3));

    const __m256 xr = _mm256_sub_ps(a_j2_p0, a_k2_p0);
    const __m256 xi = _mm256_add_ps(a_j2_p1, a_k2_p1);
    // yr = wkr*xr + wki*xi  →  fmadd.
    const __m256 yr =
        _mm256_fmadd_ps(wkr, xr, _mm256_mul_ps(wki, xi));
    // yi = wkr*xi - wki*xr  →  fmsub.
    const __m256 yi =
        _mm256_fmsub_ps(wkr, xi, _mm256_mul_ps(wki, xr));

    const __m256 a_j2_p0n = _mm256_sub_ps(a_j2_p0, yr);
    const __m256 a_j2_p1n = _mm256_sub_ps(yi, a_j2_p1);
    const __m256 a_k2_p0n = _mm256_add_ps(a_k2_p0, yr);
    const __m256 a_k2_p1n = _mm256_sub_ps(yi, a_k2_p1);

    const __m256 a_j2_0n = _mm256_unpacklo_ps(a_j2_p0n, a_j2_p1n);
    const __m256 a_j2_4n = _mm256_unpackhi_ps(a_j2_p0n, a_j2_p1n);
    const __m256 a_k2_0nt = _mm256_unpackhi_ps(a_k2_p0n, a_k2_p1n);
    const __m256 a_k2_4nt = _mm256_unpacklo_ps(a_k2_p0n, a_k2_p1n);
    const __m256 a_k2_0n =
        _mm256_shuffle_ps(a_k2_0nt, a_k2_0nt, _MM_SHUFFLE(1, 0, 3, 2));
    const __m256 a_k2_4n =
        _mm256_shuffle_ps(a_k2_4nt, a_k2_4nt, _MM_SHUFFLE(1, 0, 3, 2));

    _mm_storeu_ps(&a[j2 + 0], _mm256_castps256_ps128(a_j2_0n));
    _mm_storeu_ps(&a[j2 + 4], _mm256_castps256_ps128(a_j2_4n));
    _mm_storeu_ps(&a[j2 + 8], _mm256_extractf128_ps(a_j2_0n, 1));
    _mm_storeu_ps(&a[j2 + 12], _mm256_extractf128_ps(a_j2_4n, 1));
    _mm_storeu_ps(&a[122 - j2], _mm256_castps256_ps128(a_k2_0n));
    _mm_storeu_ps(&a[126 - j2], _mm256_castps256_ps128(a_k2_4n));
    _mm_storeu_ps(&a[114 - j2], _mm256_extractf128_ps(a_k2_0n, 1));
    _mm_storeu_ps(&a[118 - j2], _mm256_extractf128_ps(a_k2_4n, 1));
  }
  // Scalar tail (7 pairs).
  for (; j2 < 64; j1 += 1, j2 += 2) {
    const int k2 = 128 - j2;
    const int k1 = 32 - j1;
    const float wkr = 0.5f - c[k1];
    const float wki = c[j1];
    const float xr = a[j2 + 0] - a[k2 + 0];
    const float xi = a[j2 + 1] + a[k2 + 1];
    const float yr = wkr * xr + wki * xi;
    const float yi = wkr * xi - wki * xr;
    a[j2 + 0] = a[j2 + 0] - yr;
    a[j2 + 1] = yi - a[j2 + 1];
    a[k2 + 0] = yr + a[k2 + 0];
    a[k2 + 1] = yi - a[k2 + 1];
  }

  a[65] = -a[65];
}

}  // namespace webrtc

#endif  // defined(WEBRTC_ARCH_X86_FAMILY)
