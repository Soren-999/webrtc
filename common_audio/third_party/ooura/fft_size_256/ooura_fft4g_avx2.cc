/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

// AVX2 acceleration for the Ooura fft4g (fft_size_256) radix-4/radix-2
// backward FFT pass (`cftbsub`). Only the parts of the routine that map
// naturally onto wide SIMD lanes are vectorised here; the recursive
// `cft1st` helper retains the original scalar implementation (copied
// verbatim from fft4g.cc) so this translation unit stays self contained
// without modifying the original file. The middle `cftmdl` pass and the
// final butterfly tails of `cftbsub` are vectorised.
//
// The vectorised hot paths process 4 complex pairs (8 floats) per loaded
// vector at strides {0, l, 2l, 3l}. `l` is always a multiple of 8 at every
// AVX2 entry point because the `cftbsub` driver starts at `l == 8` and
// only ever doubles or quadruples it; the few code paths that can be
// reached with `l < 8` (the tiny `n == 8` case) fall back to scalar.

#include "common_audio/third_party/ooura/fft_size_256/ooura_fft4g_avx2.h"

#include "rtc_base/system/arch.h"

#if defined(WEBRTC_ARCH_X86_FAMILY)

#include <immintrin.h>

#include <cstddef>

namespace webrtc {

namespace {

// ---------------------------------------------------------------------------
// Scalar helpers reused unchanged from fft4g.cc. They are duplicated here so
// that cftbsub_AVX2 can be defined in this translation unit without exposing
// the anonymous-namespace helpers from fft4g.cc. The first-pass cft1st and
// the middle pass cftmdl are reimplemented with AVX2 below.
// ---------------------------------------------------------------------------

// AVX2 replacement for the (anonymous-namespace) scalar `cft1st` in
// fft4g.cc. Strategy:
//
//   * The first 16 floats are handled by the original scalar code (the j=0
//     and j=8 groups are special cases with unit / wk1r-only twiddles and
//     don't benefit from vectorisation).
//   * The main `for (j = 16; j < n; j += 16)` loop is processed two
//     iterations (32 floats, four radix-4 butterflies) at a time. Each
//     __m256 carries the SSE2-style packed butterfly for one iteration in
//     its low 128-bit lane and the next iteration in its high 128-bit lane,
//     so per-lane shuffles map 1:1 to the SSE2 algorithm in
//     ooura_fft_sse2.cc.
//   * If the iteration count is odd (it always is for n >= 32, since
//     (n/16 - 1) is odd for n in {32, 64, ..., 1024}), the final iteration
//     falls through to a scalar tail.
//
// Bit-equivalent with the scalar version up to floating-point reordering of
// associative sums; tests apply a small per-lane tolerance.
void cft1st_avx2(size_t n, float* a, float* w) {
  // ---- Prefix: j = 0..15. Verbatim scalar (single trip each). -------------
  {
    float x0r = a[0] + a[2];
    float x0i = a[1] + a[3];
    float x1r = a[0] - a[2];
    float x1i = a[1] - a[3];
    float x2r = a[4] + a[6];
    float x2i = a[5] + a[7];
    float x3r = a[4] - a[6];
    float x3i = a[5] - a[7];
    a[0] = x0r + x2r;
    a[1] = x0i + x2i;
    a[4] = x0r - x2r;
    a[5] = x0i - x2i;
    a[2] = x1r - x3i;
    a[3] = x1i + x3r;
    a[6] = x1r + x3i;
    a[7] = x1i - x3r;
    const float wk1r0 = w[2];
    x0r = a[8] + a[10];
    x0i = a[9] + a[11];
    x1r = a[8] - a[10];
    x1i = a[9] - a[11];
    x2r = a[12] + a[14];
    x2i = a[13] + a[15];
    x3r = a[12] - a[14];
    x3i = a[13] - a[15];
    a[8] = x0r + x2r;
    a[9] = x0i + x2i;
    a[12] = x2i - x0i;
    a[13] = x0r - x2r;
    x0r = x1r - x3i;
    x0i = x1i + x3r;
    a[10] = wk1r0 * (x0r - x0i);
    a[11] = wk1r0 * (x0r + x0i);
    x0r = x3i + x1r;
    x0i = x3r - x1i;
    a[14] = wk1r0 * (x0i - x0r);
    a[15] = wk1r0 * (x0i + x0r);
  }

  // ---- Main loop ----------------------------------------------------------
  // The mm_swap_sign pattern (-1, +1, -1, +1) per 128-bit lane mirrors
  // k_swap_sign in ooura_fft_tables_neon_sse2.h.
  const __m256 mm_swap_sign = _mm256_setr_ps(-1.0f, 1.0f, -1.0f, 1.0f,
                                              -1.0f, 1.0f, -1.0f, 1.0f);
  size_t k1 = 0;
  size_t j = 16;

  // Vector path: 2 iterations per batch (32 floats, j..j+31).
  for (; j + 16 < n; j += 32) {
    // Twiddles for iter@j (sub-A at j+0..j+7, sub-B at j+8..j+15).
    k1 += 2;
    const float wk2r0 = w[k1];
    const float wk2i0 = w[k1 + 1];
    const float wk1rA = w[2 * k1];
    const float wk1iA = w[2 * k1 + 1];
    const float wk3rA = wk1rA - 2.f * wk2i0 * wk1iA;
    const float wk3iA = 2.f * wk2i0 * wk1rA - wk1iA;
    const float wk1rB = w[2 * k1 + 2];
    const float wk1iB = w[2 * k1 + 3];
    const float wk3rB = wk1rB - 2.f * wk2r0 * wk1iB;
    const float wk3iB = 2.f * wk2r0 * wk1rB - wk1iB;

    // Twiddles for iter@j+16 (sub-C at j+16..j+23, sub-D at j+24..j+31).
    k1 += 2;
    const float wk2r1 = w[k1];
    const float wk2i1 = w[k1 + 1];
    const float wk1rC = w[2 * k1];
    const float wk1iC = w[2 * k1 + 1];
    const float wk3rC = wk1rC - 2.f * wk2i1 * wk1iC;
    const float wk3iC = 2.f * wk2i1 * wk1rC - wk1iC;
    const float wk1rD = w[2 * k1 + 2];
    const float wk1iD = w[2 * k1 + 3];
    const float wk3rD = wk1rD - 2.f * wk2r1 * wk1iD;
    const float wk3iD = 2.f * wk2r1 * wk1rD - wk1iD;

    // Twiddle vectors. Per 128-bit lane the layout is
    //   wkXrv lane = (wkXr_subA, wkXr_subA, wkXr_subB, wkXr_subB)
    //   wkXiv lane = (-wkXi_subA, +wkXi_subA, -wkXi_subB, +wkXi_subB)
    // exactly mirroring the SSE2 pattern (sign-alternating so the swap-and-
    // multiply yields the complex product without an explicit subtract).
    const __m256 wk1rv = _mm256_setr_ps(wk1rA, wk1rA, wk1rB, wk1rB,
                                         wk1rC, wk1rC, wk1rD, wk1rD);
    const __m256 wk1iv = _mm256_setr_ps(-wk1iA, wk1iA, -wk1iB, wk1iB,
                                         -wk1iC, wk1iC, -wk1iD, wk1iD);
    // For sub-B the j2 twiddle is (-wk2i, wk2r) instead of (wk2r, wk2i).
    const __m256 wk2rv = _mm256_setr_ps(wk2r0, wk2r0, -wk2i0, -wk2i0,
                                         wk2r1, wk2r1, -wk2i1, -wk2i1);
    const __m256 wk2iv = _mm256_setr_ps(-wk2i0, wk2i0, -wk2r0, wk2r0,
                                         -wk2i1, wk2i1, -wk2r1, wk2r1);
    const __m256 wk3rv = _mm256_setr_ps(wk3rA, wk3rA, wk3rB, wk3rB,
                                         wk3rC, wk3rC, wk3rD, wk3rD);
    const __m256 wk3iv = _mm256_setr_ps(-wk3iA, wk3iA, -wk3iB, wk3iB,
                                         -wk3iC, wk3iC, -wk3iD, wk3iD);

    // Load 32 floats so that low 128-bit lane = iter@j data, high lane =
    // iter@j+16 data.
    __m256 a00v = _mm256_setr_m128(_mm_loadu_ps(&a[j +  0]),
                                    _mm_loadu_ps(&a[j + 16]));
    __m256 a04v = _mm256_setr_m128(_mm_loadu_ps(&a[j +  4]),
                                    _mm_loadu_ps(&a[j + 20]));
    __m256 a08v = _mm256_setr_m128(_mm_loadu_ps(&a[j +  8]),
                                    _mm_loadu_ps(&a[j + 24]));
    __m256 a12v = _mm256_setr_m128(_mm_loadu_ps(&a[j + 12]),
                                    _mm_loadu_ps(&a[j + 28]));

    // Per-lane reshuffle into SSE2's pair-streams:
    //   a01v = (pair0_A, pair0_B | pair0_C, pair0_D)   from a00v[0..1], a08v[0..1]
    //   a23v = (pair1_*) from a00v[2..3], a08v[2..3]
    //   a45v = (pair2_*) from a04v[0..1], a12v[0..1]
    //   a67v = (pair3_*) from a04v[2..3], a12v[2..3]
    __m256 a01v = _mm256_shuffle_ps(a00v, a08v, _MM_SHUFFLE(1, 0, 1, 0));
    __m256 a23v = _mm256_shuffle_ps(a00v, a08v, _MM_SHUFFLE(3, 2, 3, 2));
    __m256 a45v = _mm256_shuffle_ps(a04v, a12v, _MM_SHUFFLE(1, 0, 1, 0));
    __m256 a67v = _mm256_shuffle_ps(a04v, a12v, _MM_SHUFFLE(3, 2, 3, 2));

    __m256 x0v = _mm256_add_ps(a01v, a23v);
    const __m256 x1v = _mm256_sub_ps(a01v, a23v);
    const __m256 x2v = _mm256_add_ps(a45v, a67v);
    const __m256 x3v = _mm256_sub_ps(a45v, a67v);

    a01v = _mm256_add_ps(x0v, x2v);          // new pair0 outputs
    x0v = _mm256_sub_ps(x0v, x2v);           // X0 - X2 (pre-twiddle for pair2)
    __m256 x0w = _mm256_shuffle_ps(x0v, x0v, _MM_SHUFFLE(2, 3, 0, 1));
    {
      const __m256 a45_0v = _mm256_mul_ps(wk2rv, x0v);
      const __m256 a45_1v = _mm256_mul_ps(wk2iv, x0w);
      a45v = _mm256_add_ps(a45_0v, a45_1v);
    }
    {
      const __m256 x3w = _mm256_shuffle_ps(x3v, x3v, _MM_SHUFFLE(2, 3, 0, 1));
      const __m256 x3s = _mm256_mul_ps(mm_swap_sign, x3w);  // (-x3i, +x3r, ...)

      x0v = _mm256_add_ps(x1v, x3s);                        // X1 + iX3
      x0w = _mm256_shuffle_ps(x0v, x0v, _MM_SHUFFLE(2, 3, 0, 1));
      const __m256 a23_0v = _mm256_mul_ps(wk1rv, x0v);
      const __m256 a23_1v = _mm256_mul_ps(wk1iv, x0w);
      a23v = _mm256_add_ps(a23_0v, a23_1v);

      x0v = _mm256_sub_ps(x1v, x3s);                        // X1 - iX3
      x0w = _mm256_shuffle_ps(x0v, x0v, _MM_SHUFFLE(2, 3, 0, 1));
      const __m256 a67_0v = _mm256_mul_ps(wk3rv, x0v);
      const __m256 a67_1v = _mm256_mul_ps(wk3iv, x0w);
      a67v = _mm256_add_ps(a67_0v, a67_1v);
    }

    // Reinterleave pair streams back into natural 8-float-per-group order.
    a00v = _mm256_shuffle_ps(a01v, a23v, _MM_SHUFFLE(1, 0, 1, 0));
    a04v = _mm256_shuffle_ps(a45v, a67v, _MM_SHUFFLE(1, 0, 1, 0));
    a08v = _mm256_shuffle_ps(a01v, a23v, _MM_SHUFFLE(3, 2, 3, 2));
    a12v = _mm256_shuffle_ps(a45v, a67v, _MM_SHUFFLE(3, 2, 3, 2));

    _mm_storeu_ps(&a[j +  0], _mm256_castps256_ps128(a00v));
    _mm_storeu_ps(&a[j +  4], _mm256_castps256_ps128(a04v));
    _mm_storeu_ps(&a[j +  8], _mm256_castps256_ps128(a08v));
    _mm_storeu_ps(&a[j + 12], _mm256_castps256_ps128(a12v));
    _mm_storeu_ps(&a[j + 16], _mm256_extractf128_ps(a00v, 1));
    _mm_storeu_ps(&a[j + 20], _mm256_extractf128_ps(a04v, 1));
    _mm_storeu_ps(&a[j + 24], _mm256_extractf128_ps(a08v, 1));
    _mm_storeu_ps(&a[j + 28], _mm256_extractf128_ps(a12v, 1));
  }

  // ---- Scalar tail: 0 or 1 remaining iterations ---------------------------
  for (; j < n; j += 16) {
    k1 += 2;
    const size_t k2 = 2 * k1;
    float wk2r = w[k1];
    float wk2i = w[k1 + 1];
    float wk1r = w[k2];
    float wk1i = w[k2 + 1];
    float wk3r = wk1r - 2.f * wk2i * wk1i;
    float wk3i = 2.f * wk2i * wk1r - wk1i;
    float x0r = a[j] + a[j + 2];
    float x0i = a[j + 1] + a[j + 3];
    float x1r = a[j] - a[j + 2];
    float x1i = a[j + 1] - a[j + 3];
    float x2r = a[j + 4] + a[j + 6];
    float x2i = a[j + 5] + a[j + 7];
    float x3r = a[j + 4] - a[j + 6];
    float x3i = a[j + 5] - a[j + 7];
    a[j] = x0r + x2r;
    a[j + 1] = x0i + x2i;
    x0r -= x2r;
    x0i -= x2i;
    a[j + 4] = wk2r * x0r - wk2i * x0i;
    a[j + 5] = wk2r * x0i + wk2i * x0r;
    x0r = x1r - x3i;
    x0i = x1i + x3r;
    a[j + 2] = wk1r * x0r - wk1i * x0i;
    a[j + 3] = wk1r * x0i + wk1i * x0r;
    x0r = x1r + x3i;
    x0i = x1i - x3r;
    a[j + 6] = wk3r * x0r - wk3i * x0i;
    a[j + 7] = wk3r * x0i + wk3i * x0r;
    wk1r = w[k2 + 2];
    wk1i = w[k2 + 3];
    wk3r = wk1r - 2.f * wk2r * wk1i;
    wk3i = 2.f * wk2r * wk1r - wk1i;
    x0r = a[j + 8] + a[j + 10];
    x0i = a[j + 9] + a[j + 11];
    x1r = a[j + 8] - a[j + 10];
    x1i = a[j + 9] - a[j + 11];
    x2r = a[j + 12] + a[j + 14];
    x2i = a[j + 13] + a[j + 15];
    x3r = a[j + 12] - a[j + 14];
    x3i = a[j + 13] - a[j + 15];
    a[j + 8] = x0r + x2r;
    a[j + 9] = x0i + x2i;
    x0r -= x2r;
    x0i -= x2i;
    a[j + 12] = -wk2i * x0r - wk2r * x0i;
    a[j + 13] = -wk2i * x0i + wk2r * x0r;
    x0r = x1r - x3i;
    x0i = x1i + x3r;
    a[j + 10] = wk1r * x0r - wk1i * x0i;
    a[j + 11] = wk1r * x0i + wk1i * x0r;
    x0r = x1r + x3i;
    x0i = x1i - x3r;
    a[j + 14] = wk3r * x0r - wk3i * x0i;
    a[j + 15] = wk3r * x0i + wk3i * x0r;
  }
}

// Mask that flips the sign bit of every imaginary (odd) lane in a packed
// __m256 holding 4 interleaved complex pairs (r,i,r,i,r,i,r,i).
inline __m256 NegImagMask() {
  return _mm256_castsi256_ps(_mm256_setr_epi32(
      0, static_cast<int>(0x80000000u), 0, static_cast<int>(0x80000000u),
      0, static_cast<int>(0x80000000u), 0, static_cast<int>(0x80000000u)));
}

// Mask that flips the sign bit of every real (even) lane in the same layout.
inline __m256 NegRealMask() {
  return _mm256_castsi256_ps(_mm256_setr_epi32(
      static_cast<int>(0x80000000u), 0, static_cast<int>(0x80000000u), 0,
      static_cast<int>(0x80000000u), 0, static_cast<int>(0x80000000u), 0));
}

// Per-pair swap of (re, im). With AVX `_mm256_permute_ps` shuffles only
// within each 128-bit lane, which is exactly what we want (2 complex pairs
// per lane).
inline __m256 SwapReIm(__m256 x) {
  return _mm256_permute_ps(x, _MM_SHUFFLE(2, 3, 0, 1));
}

// Multiply by +i per complex pair: (r, i) -> (-i, r).
inline __m256 MulByI(__m256 x, __m256 neg_real_mask) {
  return _mm256_xor_ps(SwapReIm(x), neg_real_mask);
}

// Complex multiplication of each pair in `x` by the broadcast scalar
// (wr, wi): result_re = wr*re - wi*im;  result_im = wr*im + wi*re.
inline __m256 ComplexMulBcast(__m256 x, __m256 wr, __m256 wi) {
  const __m256 m1 = _mm256_mul_ps(wr, x);
  const __m256 m2 = _mm256_mul_ps(wi, SwapReIm(x));
  return _mm256_addsub_ps(m1, m2);
}

// Performs the radix-4 forward butterfly for 4 complex pairs (8 floats)
// at `a_j`, with constant broadcast twiddles applied to the j1/j2/j3
// outputs. `wk*_v` registers must contain the twiddle replicated across
// all 8 lanes. Mirrors a single (vectorised) iteration of the inner loops
// inside cftmdl's third block.
inline void Radix4FwdButterflyTwiddled(
    float* a_j, size_t l, size_t l2, size_t l3,
    __m256 wk1r, __m256 wk1i,
    __m256 wk2r, __m256 wk2i,
    __m256 wk3r, __m256 wk3i,
    __m256 neg_real_mask) {
  const __m256 A = _mm256_loadu_ps(a_j);
  const __m256 B = _mm256_loadu_ps(a_j + l);
  const __m256 C = _mm256_loadu_ps(a_j + l2);
  const __m256 D = _mm256_loadu_ps(a_j + l3);

  const __m256 X0 = _mm256_add_ps(A, B);
  const __m256 X1 = _mm256_sub_ps(A, B);
  const __m256 X2 = _mm256_add_ps(C, D);
  const __m256 X3 = _mm256_sub_ps(C, D);
  const __m256 iX3 = MulByI(X3, neg_real_mask);

  _mm256_storeu_ps(a_j,      _mm256_add_ps(X0, X2));
  _mm256_storeu_ps(a_j + l2,
                   ComplexMulBcast(_mm256_sub_ps(X0, X2), wk2r, wk2i));
  _mm256_storeu_ps(a_j + l,
                   ComplexMulBcast(_mm256_add_ps(X1, iX3), wk1r, wk1i));
  _mm256_storeu_ps(a_j + l3,
                   ComplexMulBcast(_mm256_sub_ps(X1, iX3), wk3r, wk3i));
}

// AVX2 replacement for the (anonymous-namespace) scalar `cftmdl` in
// fft4g.cc. Semantically equivalent for any `l` that is a multiple of 8
// (the only sizes ever reached from `cftbsub_AVX2`'s driver). For smaller
// `l` the caller must use the scalar implementation.
void cftmdl_avx2(size_t n, size_t l, float* a, float* w) {
  const __m256 neg_real_mask = NegRealMask();
  const size_t m = l << 2;
  const size_t l2 = l << 1;
  const size_t l3 = l + l2;

  // ---- Block 1: no-twiddle radix-4 butterfly, j = 0..l-1 -------------------
  for (size_t j = 0; j < l; j += 8) {
    const __m256 A = _mm256_loadu_ps(&a[j]);
    const __m256 B = _mm256_loadu_ps(&a[j + l]);
    const __m256 C = _mm256_loadu_ps(&a[j + l2]);
    const __m256 D = _mm256_loadu_ps(&a[j + l3]);

    const __m256 X0 = _mm256_add_ps(A, B);
    const __m256 X1 = _mm256_sub_ps(A, B);
    const __m256 X2 = _mm256_add_ps(C, D);
    const __m256 X3 = _mm256_sub_ps(C, D);
    const __m256 iX3 = MulByI(X3, neg_real_mask);

    _mm256_storeu_ps(&a[j],      _mm256_add_ps(X0, X2));
    _mm256_storeu_ps(&a[j + l2], _mm256_sub_ps(X0, X2));
    _mm256_storeu_ps(&a[j + l],  _mm256_add_ps(X1, iX3));
    _mm256_storeu_ps(&a[j + l3], _mm256_sub_ps(X1, iX3));
  }

  // ---- Block 2: special wk1r-only twiddle, j = m..m+l-1 --------------------
  // Scalar form:
  //   a[j]    = x0r + x2r;          a[j+1]   = x0i + x2i;   -> X0 + X2
  //   a[j2]   = x2i - x0i;          a[j2+1]  = x0r - x2r;   -> i*(X0 - X2)
  //   U = (x1r - x3i, x1i + x3r);                              -> X1 + i*X3
  //   a[j1]   = wk1r * (U.r - U.i); a[j1+1]  = wk1r * (U.r + U.i);
  //                                                            -> wk1r * addsub(U, swap(U))
  //   W = (x1r + x3i, -(x1i - x3r));                           -> neg_imag(X1 - i*X3)
  //   a[j3]   = wk1r * (W.i - W.r); a[j3+1]  = wk1r * (W.i + W.r);
  //   This simplifies to wk1r * (i * addsub(X1 - iX3, swap(X1 - iX3))).
  {
    const __m256 wk1r_v = _mm256_broadcast_ss(&w[2]);
    for (size_t j = m; j < m + l; j += 8) {
      const __m256 A = _mm256_loadu_ps(&a[j]);
      const __m256 B = _mm256_loadu_ps(&a[j + l]);
      const __m256 C = _mm256_loadu_ps(&a[j + l2]);
      const __m256 D = _mm256_loadu_ps(&a[j + l3]);

      const __m256 X0 = _mm256_add_ps(A, B);
      const __m256 X1 = _mm256_sub_ps(A, B);
      const __m256 X2 = _mm256_add_ps(C, D);
      const __m256 X3 = _mm256_sub_ps(C, D);
      const __m256 iX3 = MulByI(X3, neg_real_mask);

      _mm256_storeu_ps(&a[j], _mm256_add_ps(X0, X2));

      // j2 := i * (X0 - X2).
      _mm256_storeu_ps(&a[j + l2],
                       MulByI(_mm256_sub_ps(X0, X2), neg_real_mask));

      // j1 := wk1r * addsub(U, swap(U)) where U = X1 + iX3.
      const __m256 U = _mm256_add_ps(X1, iX3);
      const __m256 j1_unscaled = _mm256_addsub_ps(U, SwapReIm(U));
      _mm256_storeu_ps(&a[j + l], _mm256_mul_ps(j1_unscaled, wk1r_v));

      // j3 := wk1r * i * addsub(W, swap(W)) where W = X1 - iX3.
      const __m256 W = _mm256_sub_ps(X1, iX3);
      const __m256 j3_unscaled =
          MulByI(_mm256_addsub_ps(W, SwapReIm(W)), neg_real_mask);
      _mm256_storeu_ps(&a[j + l3], _mm256_mul_ps(j3_unscaled, wk1r_v));
    }
  }

  // ---- Block 3: outer k loop, two twiddled inner butterflies per k --------
  size_t k1 = 0;
  const size_t m2 = 2 * m;
  for (size_t k = m2; k < n; k += m2) {
    k1 += 2;
    const size_t k2 = 2 * k1;
    const float wk2r = w[k1];
    const float wk2i = w[k1 + 1];

    // Sub-loop A: j = k..k+l-1; j2 twiddle (wk2r, wk2i).
    {
      const float wk1r_a = w[k2];
      const float wk1i_a = w[k2 + 1];
      const float wk3r_a = wk1r_a - 2.f * wk2i * wk1i_a;
      const float wk3i_a = 2.f * wk2i * wk1r_a - wk1i_a;

      const __m256 wk1r_v = _mm256_set1_ps(wk1r_a);
      const __m256 wk1i_v = _mm256_set1_ps(wk1i_a);
      const __m256 wk2r_v = _mm256_set1_ps(wk2r);
      const __m256 wk2i_v = _mm256_set1_ps(wk2i);
      const __m256 wk3r_v = _mm256_set1_ps(wk3r_a);
      const __m256 wk3i_v = _mm256_set1_ps(wk3i_a);

      for (size_t j = k; j < k + l; j += 8) {
        Radix4FwdButterflyTwiddled(&a[j], l, l2, l3,
                                   wk1r_v, wk1i_v, wk2r_v, wk2i_v,
                                   wk3r_v, wk3i_v, neg_real_mask);
      }
    }

    // Sub-loop B: j = k+m..k+m+l-1; j2 twiddle becomes (-wk2i, wk2r).
    {
      const float wk1r_b = w[k2 + 2];
      const float wk1i_b = w[k2 + 3];
      const float wk3r_b = wk1r_b - 2.f * wk2r * wk1i_b;
      const float wk3i_b = 2.f * wk2r * wk1r_b - wk1i_b;

      const __m256 wk1r_v = _mm256_set1_ps(wk1r_b);
      const __m256 wk1i_v = _mm256_set1_ps(wk1i_b);
      const __m256 wk2r_v = _mm256_set1_ps(-wk2i);  // swapped role
      const __m256 wk2i_v = _mm256_set1_ps(wk2r);   // swapped role
      const __m256 wk3r_v = _mm256_set1_ps(wk3r_b);
      const __m256 wk3i_v = _mm256_set1_ps(wk3i_b);

      for (size_t j = k + m; j < k + m + l; j += 8) {
        Radix4FwdButterflyTwiddled(&a[j], l, l2, l3,
                                   wk1r_v, wk1i_v, wk2r_v, wk2i_v,
                                   wk3r_v, wk3i_v, neg_real_mask);
      }
    }
  }
}

}  // namespace

// AVX2 implementation of the Ooura cftbsub routine.
//
// Semantically identical to the scalar cftbsub in fft4g.cc. Only the final
// butterfly tails are vectorised; the recursive cft1st / cftmdl passes are
// reused unchanged. The vectorisation is bit-equivalent for the radix-2
// path and produces results within ULP-level floating-point reordering
// differences for the radix-4 path (operations are evaluated in the same
// order per lane as the scalar code).
void cftbsub_AVX2(size_t n, float* a, float* w) {
  size_t l = 2;
  if (n > 8) {
    cft1st_avx2(n, a, w);
    l = 8;
    while ((l << 2) < n) {
      // l is always a multiple of 8 here (starts at 8, doubles by 4 each
      // iteration), so the AVX2 cftmdl is always applicable.
      cftmdl_avx2(n, l, a, w);
      l <<= 2;
    }
  }

  if ((l << 2) == n) {
    // Radix-4 final butterfly. For n >= 32 the cft1st/cftmdl cascade leaves
    // l in {8, 32, 128, 512, ...}; for the tiny n == 8 case l == 2, in which
    // case the four 8-float spans (strides l, 2l, 3l) overlap and we have to
    // fall back to scalar. l is always a multiple of 8 when l >= 8.
    if (l < 8) {
      for (size_t j = 0; j < l; j += 2) {
        const size_t j1 = j + l;
        const size_t j2 = j1 + l;
        const size_t j3 = j2 + l;
        const float x0r = a[j] + a[j1];
        const float x0i = -a[j + 1] - a[j1 + 1];
        const float x1r = a[j] - a[j1];
        const float x1i = -a[j + 1] + a[j1 + 1];
        const float x2r = a[j2] + a[j3];
        const float x2i = a[j2 + 1] + a[j3 + 1];
        const float x3r = a[j2] - a[j3];
        const float x3i = a[j2 + 1] - a[j3 + 1];
        a[j] = x0r + x2r;
        a[j + 1] = x0i - x2i;
        a[j2] = x0r - x2r;
        a[j2 + 1] = x0i + x2i;
        a[j1] = x1r - x3i;
        a[j1 + 1] = x1i - x3r;
        a[j3] = x1r + x3i;
        a[j3 + 1] = x1i + x3r;
      }
      return;
    }
    const __m256 neg_imag_mask = NegImagMask();
    const size_t l2 = l << 1;
    const size_t l3 = l + l2;
    for (size_t j = 0; j < l; j += 8) {
      const __m256 A = _mm256_loadu_ps(&a[j]);
      const __m256 B = _mm256_loadu_ps(&a[j + l]);
      const __m256 C = _mm256_loadu_ps(&a[j + l2]);
      const __m256 D = _mm256_loadu_ps(&a[j + l3]);

      // X0/X1 carry the conjugate (imag negated) of (A+B) and (A-B).
      const __m256 X0 = _mm256_xor_ps(_mm256_add_ps(A, B), neg_imag_mask);
      const __m256 X1 = _mm256_xor_ps(_mm256_sub_ps(A, B), neg_imag_mask);
      const __m256 X2 = _mm256_add_ps(C, D);
      const __m256 X3 = _mm256_sub_ps(C, D);

      // Conjugate of X2 and (im,re) swap of X3 within each complex pair.
      const __m256 X2n = _mm256_xor_ps(X2, neg_imag_mask);
      const __m256 X3s = _mm256_permute_ps(X3, _MM_SHUFFLE(2, 3, 0, 1));

      _mm256_storeu_ps(&a[j],       _mm256_add_ps(X0, X2n));
      _mm256_storeu_ps(&a[j + l2],  _mm256_sub_ps(X0, X2n));
      _mm256_storeu_ps(&a[j + l],   _mm256_sub_ps(X1, X3s));
      _mm256_storeu_ps(&a[j + l3],  _mm256_add_ps(X1, X3s));
    }
  } else {
    // Radix-2 final butterfly (l == n/2). l is in {2, 32, 128, 512, ...} for
    // the call sites we care about; when l >= 8 it is always a multiple of 8.
    if (l >= 8) {
      const __m256 neg_imag_mask = NegImagMask();
      for (size_t j = 0; j < l; j += 8) {
        const __m256 A = _mm256_loadu_ps(&a[j]);
        const __m256 B = _mm256_loadu_ps(&a[j + l]);
        const __m256 sum = _mm256_xor_ps(_mm256_add_ps(A, B), neg_imag_mask);
        const __m256 dif = _mm256_xor_ps(_mm256_sub_ps(A, B), neg_imag_mask);
        _mm256_storeu_ps(&a[j], sum);
        _mm256_storeu_ps(&a[j + l], dif);
      }
    } else {
      for (size_t j = 0; j < l; j += 2) {
        const size_t j1 = j + l;
        const float x0r = a[j] - a[j1];
        const float x0i = -a[j + 1] + a[j1 + 1];
        a[j] += a[j1];
        a[j + 1] = -a[j + 1] - a[j1 + 1];
        a[j1] = x0r;
        a[j1 + 1] = x0i;
      }
    }
  }
}

// AVX2 implementation of the Ooura cftfsub routine (forward complex FFT).
//
// Structurally a mirror image of cftbsub_AVX2: the recursive cft1st / cftmdl
// cascade is shared (those passes are sign-agnostic and already vectorised),
// and only the final radix-4 / radix-2 butterfly differs. The forward
// variant has no conjugation step on the final outputs, so the radix-4 tail
// is identical to cftmdl's no-twiddle Block 1 and the radix-2 tail is a
// plain sum/diff.
void cftfsub_AVX2(size_t n, float* a, float* w) {
  size_t l = 2;
  if (n > 8) {
    cft1st_avx2(n, a, w);
    l = 8;
    while ((l << 2) < n) {
      cftmdl_avx2(n, l, a, w);
      l <<= 2;
    }
  }

  if ((l << 2) == n) {
    // Radix-4 final butterfly:
    //   a[j]    = X0 + X2
    //   a[j+l]  = X1 + i*X3
    //   a[j+l2] = X0 - X2
    //   a[j+l3] = X1 - i*X3
    if (l < 8) {
      // n == 8 with l == 2: the four strided spans overlap (stride l = 2,
      // span size 8 floats), so fall back to scalar.
      for (size_t j = 0; j < l; j += 2) {
        const size_t j1 = j + l;
        const size_t j2 = j1 + l;
        const size_t j3 = j2 + l;
        const float x0r = a[j] + a[j1];
        const float x0i = a[j + 1] + a[j1 + 1];
        const float x1r = a[j] - a[j1];
        const float x1i = a[j + 1] - a[j1 + 1];
        const float x2r = a[j2] + a[j3];
        const float x2i = a[j2 + 1] + a[j3 + 1];
        const float x3r = a[j2] - a[j3];
        const float x3i = a[j2 + 1] - a[j3 + 1];
        a[j] = x0r + x2r;
        a[j + 1] = x0i + x2i;
        a[j2] = x0r - x2r;
        a[j2 + 1] = x0i - x2i;
        a[j1] = x1r - x3i;
        a[j1 + 1] = x1i + x3r;
        a[j3] = x1r + x3i;
        a[j3 + 1] = x1i - x3r;
      }
      return;
    }
    const __m256 neg_real_mask = NegRealMask();
    const size_t l2 = l << 1;
    const size_t l3 = l + l2;
    for (size_t j = 0; j < l; j += 8) {
      const __m256 A = _mm256_loadu_ps(&a[j]);
      const __m256 B = _mm256_loadu_ps(&a[j + l]);
      const __m256 C = _mm256_loadu_ps(&a[j + l2]);
      const __m256 D = _mm256_loadu_ps(&a[j + l3]);

      const __m256 X0 = _mm256_add_ps(A, B);
      const __m256 X1 = _mm256_sub_ps(A, B);
      const __m256 X2 = _mm256_add_ps(C, D);
      const __m256 X3 = _mm256_sub_ps(C, D);
      const __m256 iX3 = MulByI(X3, neg_real_mask);

      _mm256_storeu_ps(&a[j],       _mm256_add_ps(X0, X2));
      _mm256_storeu_ps(&a[j + l2],  _mm256_sub_ps(X0, X2));
      _mm256_storeu_ps(&a[j + l],   _mm256_add_ps(X1, iX3));
      _mm256_storeu_ps(&a[j + l3],  _mm256_sub_ps(X1, iX3));
    }
  } else {
    // Radix-2 final butterfly (l == n/2):
    //   a[j..]   = A + B
    //   a[j+l..] = A - B
    if (l >= 8) {
      for (size_t j = 0; j < l; j += 8) {
        const __m256 A = _mm256_loadu_ps(&a[j]);
        const __m256 B = _mm256_loadu_ps(&a[j + l]);
        _mm256_storeu_ps(&a[j],       _mm256_add_ps(A, B));
        _mm256_storeu_ps(&a[j + l],   _mm256_sub_ps(A, B));
      }
    } else {
      for (size_t j = 0; j < l; j += 2) {
        const size_t j1 = j + l;
        const float x0r = a[j] - a[j1];
        const float x0i = a[j + 1] - a[j1 + 1];
        a[j] += a[j1];
        a[j + 1] += a[j1 + 1];
        a[j1] = x0r;
        a[j1 + 1] = x0i;
      }
    }
  }
}

// ---------------------------------------------------------------------------
// AVX2 implementations of the Ooura rftfsub / rftbsub real-FFT twist passes.
//
// Scalar reference (from fft4g.cc), per iteration j = 2, 4, ..., m-2 with
// m = n/2, ks = 2*nc/m and kk += ks:
//
//   wkr = 0.5f - c[nc - kk];   wki = c[kk];
//   xr  = a[j]   - a[k];       xi  = a[j+1] + a[k+1];     k = n - j
//   yr  = wkr*xr -/+ wki*xi;   yi  = wkr*xi +/- wki*xr;   (- for f, + for b)
//   a[j]   -= yr;              a[j+1] -= yi  (f)  |  = yi - a[j+1]   (b)
//   a[k]   += yr;              a[k+1] -= yi  (f)  |  = yi - a[k+1]   (b)
//
// The two arrays touched per iteration (a[j..j+1] and a[k..k+1]) are disjoint
// for all j < m, so 4 iterations can be packed into one __m256 on each side.
// The forward span a[j..j+7] is contiguous in iteration order; the mirror
// span a[n-j-6..n-j+1] is contiguous in memory but holds the four mirror
// pairs in reverse iteration order — we fix this with a single
// _mm256_permutevar8x32_ps using the per-pair-reverse pattern {6,7,4,5,2,3,
// 0,1}. The same permutation is its own inverse so we reuse it before
// storing back.
//
// Twiddles change every iteration (and `c` is indexed with stride `ks` which
// is not always 1 when the lookup tables were sized for a larger n). We
// therefore gather the 4 twiddles per batch into a small scalar buffer and
// expand them with _mm256_set_ps; this is a tiny fraction of the total work
// (~8 loads per 16 floats of arithmetic).
// ---------------------------------------------------------------------------

namespace {

// Build (a,a,b,b,c,c,d,d) from four scalars. The values map to pair 0..3.
inline __m256 BroadcastPerPair(float a, float b, float c, float d) {
  return _mm256_setr_ps(a, a, b, b, c, c, d, d);
}

// Reverse 4-pair order within a __m256 holding (p0,p1,p2,p3) = (r0,i0, r1,i1,
// r2,i2, r3,i3). Result: (p3,p2,p1,p0). Self-inverse permutation.
inline __m256 ReversePairs(__m256 x) {
  const __m256i idx = _mm256_setr_epi32(6, 7, 4, 5, 2, 3, 0, 1);
  return _mm256_permutevar8x32_ps(x, idx);
}

}  // namespace

void rftfsub_AVX2(size_t n, float* a, size_t nc, float* c) {
  const size_t m = n >> 1;
  const size_t ks = 2 * nc / m;
  size_t kk = 0;
  size_t j = 2;

  // Vector path: 4 iterations per batch (8 floats per side). Requires the
  // four mirror pairs (j+6 < m, k = n-j-6 ... n-j+1) to not overlap the
  // forward span. Since k > j when j < m and the mirror span ends at
  // n-j+1 = n-j+1, while the forward span ends at j+7, we need
  // j + 7 < n - j - 6, i.e. 2*j < n - 13, i.e. j <= (n-14)/2. Equivalently
  // we require j + 8 <= m (j+7 < m means the last forward pair is still
  // strictly below the midpoint, and by symmetry its mirror is strictly
  // above j+7).
  for (; j + 8 <= m; j += 8) {
    float wkr_buf[4];
    float wki_buf[4];
    for (int i = 0; i < 4; ++i) {
      const size_t kki = kk + static_cast<size_t>(i + 1) * ks;
      wkr_buf[i] = 0.5f - c[nc - kki];
      wki_buf[i] = c[kki];
    }
    const __m256 WKR = BroadcastPerPair(wkr_buf[0], wkr_buf[1],
                                        wkr_buf[2], wkr_buf[3]);
    const __m256 WKI = BroadcastPerPair(wki_buf[0], wki_buf[1],
                                        wki_buf[2], wki_buf[3]);

    const __m256 F = _mm256_loadu_ps(&a[j]);
    const __m256 K = ReversePairs(_mm256_loadu_ps(&a[n - j - 6]));

    // X per pair: (F.r - K.r, F.i + K.i) -- exactly addsub(F, K).
    const __m256 X = _mm256_addsub_ps(F, K);

    // Y per pair: (wkr*xr - wki*xi, wkr*xi + wki*xr) = complex_mul(W, X).
    const __m256 Y = ComplexMulBcast(X, WKR, WKI);

    // F' = F - Y                       (both real and imag of F are reduced)
    // K' = K + (yr, -yi)               (imag flip on Y)
    _mm256_storeu_ps(&a[j], _mm256_sub_ps(F, Y));

    const __m256 K_new =
        _mm256_add_ps(K, _mm256_xor_ps(Y, NegImagMask()));
    _mm256_storeu_ps(&a[n - j - 6], ReversePairs(K_new));

    kk += 4 * ks;
  }

  // Scalar tail (handles the last 0..3 iterations near the midpoint, and the
  // entire loop for tiny n where the vector loop never fires).
  for (; j < m; j += 2) {
    const size_t k = n - j;
    kk += ks;
    const float wkr = 0.5f - c[nc - kk];
    const float wki = c[kk];
    const float xr = a[j] - a[k];
    const float xi = a[j + 1] + a[k + 1];
    const float yr = wkr * xr - wki * xi;
    const float yi = wkr * xi + wki * xr;
    a[j] -= yr;
    a[j + 1] -= yi;
    a[k] += yr;
    a[k + 1] -= yi;
  }
}

void rftbsub_AVX2(size_t n, float* a, size_t nc, float* c) {
  a[1] = -a[1];
  const size_t m = n >> 1;
  const size_t ks = 2 * nc / m;
  size_t kk = 0;
  size_t j = 2;

  const __m256 neg_imag_mask = NegImagMask();

  for (; j + 8 <= m; j += 8) {
    float wkr_buf[4];
    float wki_buf[4];
    for (int i = 0; i < 4; ++i) {
      const size_t kki = kk + static_cast<size_t>(i + 1) * ks;
      wkr_buf[i] = 0.5f - c[nc - kki];
      wki_buf[i] = c[kki];
    }
    const __m256 WKR = BroadcastPerPair(wkr_buf[0], wkr_buf[1],
                                        wkr_buf[2], wkr_buf[3]);
    const __m256 WKI = BroadcastPerPair(wki_buf[0], wki_buf[1],
                                        wki_buf[2], wki_buf[3]);

    const __m256 F = _mm256_loadu_ps(&a[j]);
    const __m256 K = ReversePairs(_mm256_loadu_ps(&a[n - j - 6]));

    // Same X as forward: (F.r - K.r, F.i + K.i).
    const __m256 X = _mm256_addsub_ps(F, K);

    // Backward twist uses the conjugate twiddle (wkr, -wki):
    //   yr =  wkr*xr + wki*xi
    //   yi =  wkr*xi - wki*xr
    // ComplexMulBcast(X, WKR, -WKI) yields exactly that.
    const __m256 neg_wki = _mm256_sub_ps(_mm256_setzero_ps(), WKI);
    const __m256 Y = ComplexMulBcast(X, WKR, neg_wki);

    // Update:
    //   F.r' = F.r - yr;   F.i' = yi - F.i     -->  (F - Y) with imag negated
    //   K.r' = K.r + yr;   K.i' = yi - K.i     -->  (K with imag negated) + Y
    _mm256_storeu_ps(&a[j],
                     _mm256_xor_ps(_mm256_sub_ps(F, Y), neg_imag_mask));

    const __m256 K_new =
        _mm256_add_ps(_mm256_xor_ps(K, neg_imag_mask), Y);
    _mm256_storeu_ps(&a[n - j - 6], ReversePairs(K_new));

    kk += 4 * ks;
  }

  for (; j < m; j += 2) {
    const size_t k = n - j;
    kk += ks;
    const float wkr = 0.5f - c[nc - kk];
    const float wki = c[kk];
    const float xr = a[j] - a[k];
    const float xi = a[j + 1] + a[k + 1];
    const float yr = wkr * xr + wki * xi;
    const float yi = wkr * xi - wki * xr;
    a[j] -= yr;
    a[j + 1] = yi - a[j + 1];
    a[k] += yr;
    a[k + 1] = yi - a[k + 1];
  }
  a[m + 1] = -a[m + 1];
}

}  // namespace webrtc

#endif  // WEBRTC_ARCH_X86_FAMILY
