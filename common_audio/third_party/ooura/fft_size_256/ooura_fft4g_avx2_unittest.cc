/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "common_audio/third_party/ooura/fft_size_256/ooura_fft4g_avx2.h"

#include "rtc_base/system/arch.h"

#if defined(WEBRTC_ARCH_X86_FAMILY)

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <limits>
#include <vector>

#include "common_audio/third_party/ooura/fft_size_256/fft4g.h"
#include "rtc_base/cpu_info.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

// ---------------------------------------------------------------------------
// Reference scalar `cftbsub` copied verbatim from fft4g.cc (anonymous
// namespace), together with the `cft1st`/`cftmdl` helpers it depends on.
// Used as the bit-exact (per-lane) baseline for the AVX2 implementation.
// ---------------------------------------------------------------------------

void RefCft1st(size_t n, float* a, float* w) {
  size_t j, k1, k2;
  float wk1r, wk1i, wk2r, wk2i, wk3r, wk3i;
  float x0r, x0i, x1r, x1i, x2r, x2i, x3r, x3i;

  x0r = a[0] + a[2];
  x0i = a[1] + a[3];
  x1r = a[0] - a[2];
  x1i = a[1] - a[3];
  x2r = a[4] + a[6];
  x2i = a[5] + a[7];
  x3r = a[4] - a[6];
  x3i = a[5] - a[7];
  a[0] = x0r + x2r;
  a[1] = x0i + x2i;
  a[4] = x0r - x2r;
  a[5] = x0i - x2i;
  a[2] = x1r - x3i;
  a[3] = x1i + x3r;
  a[6] = x1r + x3i;
  a[7] = x1i - x3r;
  wk1r = w[2];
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
  a[10] = wk1r * (x0r - x0i);
  a[11] = wk1r * (x0r + x0i);
  x0r = x3i + x1r;
  x0i = x3r - x1i;
  a[14] = wk1r * (x0i - x0r);
  a[15] = wk1r * (x0i + x0r);
  k1 = 0;
  for (j = 16; j < n; j += 16) {
    k1 += 2;
    k2 = 2 * k1;
    wk2r = w[k1];
    wk2i = w[k1 + 1];
    wk1r = w[k2];
    wk1i = w[k2 + 1];
    wk3r = wk1r - 2 * wk2i * wk1i;
    wk3i = 2 * wk2i * wk1r - wk1i;
    x0r = a[j] + a[j + 2];
    x0i = a[j + 1] + a[j + 3];
    x1r = a[j] - a[j + 2];
    x1i = a[j + 1] - a[j + 3];
    x2r = a[j + 4] + a[j + 6];
    x2i = a[j + 5] + a[j + 7];
    x3r = a[j + 4] - a[j + 6];
    x3i = a[j + 5] - a[j + 7];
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
    wk3r = wk1r - 2 * wk2r * wk1i;
    wk3i = 2 * wk2r * wk1r - wk1i;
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

void RefCftmdl(size_t n, size_t l, float* a, float* w) {
  size_t j, j1, j2, j3, k, k1, k2, m, m2;
  float wk1r, wk1i, wk2r, wk2i, wk3r, wk3i;
  float x0r, x0i, x1r, x1i, x2r, x2i, x3r, x3i;

  m = l << 2;
  for (j = 0; j < l; j += 2) {
    j1 = j + l;
    j2 = j1 + l;
    j3 = j2 + l;
    x0r = a[j] + a[j1];
    x0i = a[j + 1] + a[j1 + 1];
    x1r = a[j] - a[j1];
    x1i = a[j + 1] - a[j1 + 1];
    x2r = a[j2] + a[j3];
    x2i = a[j2 + 1] + a[j3 + 1];
    x3r = a[j2] - a[j3];
    x3i = a[j2 + 1] - a[j3 + 1];
    a[j] = x0r + x2r;
    a[j + 1] = x0i + x2i;
    a[j2] = x0r - x2r;
    a[j2 + 1] = x0i - x2i;
    a[j1] = x1r - x3i;
    a[j1 + 1] = x1i + x3r;
    a[j3] = x1r + x3i;
    a[j3 + 1] = x1i - x3r;
  }
  wk1r = w[2];
  for (j = m; j < l + m; j += 2) {
    j1 = j + l;
    j2 = j1 + l;
    j3 = j2 + l;
    x0r = a[j] + a[j1];
    x0i = a[j + 1] + a[j1 + 1];
    x1r = a[j] - a[j1];
    x1i = a[j + 1] - a[j1 + 1];
    x2r = a[j2] + a[j3];
    x2i = a[j2 + 1] + a[j3 + 1];
    x3r = a[j2] - a[j3];
    x3i = a[j2 + 1] - a[j3 + 1];
    a[j] = x0r + x2r;
    a[j + 1] = x0i + x2i;
    a[j2] = x2i - x0i;
    a[j2 + 1] = x0r - x2r;
    x0r = x1r - x3i;
    x0i = x1i + x3r;
    a[j1] = wk1r * (x0r - x0i);
    a[j1 + 1] = wk1r * (x0r + x0i);
    x0r = x3i + x1r;
    x0i = x3r - x1i;
    a[j3] = wk1r * (x0i - x0r);
    a[j3 + 1] = wk1r * (x0i + x0r);
  }
  k1 = 0;
  m2 = 2 * m;
  for (k = m2; k < n; k += m2) {
    k1 += 2;
    k2 = 2 * k1;
    wk2r = w[k1];
    wk2i = w[k1 + 1];
    wk1r = w[k2];
    wk1i = w[k2 + 1];
    wk3r = wk1r - 2 * wk2i * wk1i;
    wk3i = 2 * wk2i * wk1r - wk1i;
    for (j = k; j < l + k; j += 2) {
      j1 = j + l;
      j2 = j1 + l;
      j3 = j2 + l;
      x0r = a[j] + a[j1];
      x0i = a[j + 1] + a[j1 + 1];
      x1r = a[j] - a[j1];
      x1i = a[j + 1] - a[j1 + 1];
      x2r = a[j2] + a[j3];
      x2i = a[j2 + 1] + a[j3 + 1];
      x3r = a[j2] - a[j3];
      x3i = a[j2 + 1] - a[j3 + 1];
      a[j] = x0r + x2r;
      a[j + 1] = x0i + x2i;
      x0r -= x2r;
      x0i -= x2i;
      a[j2] = wk2r * x0r - wk2i * x0i;
      a[j2 + 1] = wk2r * x0i + wk2i * x0r;
      x0r = x1r - x3i;
      x0i = x1i + x3r;
      a[j1] = wk1r * x0r - wk1i * x0i;
      a[j1 + 1] = wk1r * x0i + wk1i * x0r;
      x0r = x1r + x3i;
      x0i = x1i - x3r;
      a[j3] = wk3r * x0r - wk3i * x0i;
      a[j3 + 1] = wk3r * x0i + wk3i * x0r;
    }
    wk1r = w[k2 + 2];
    wk1i = w[k2 + 3];
    wk3r = wk1r - 2 * wk2r * wk1i;
    wk3i = 2 * wk2r * wk1r - wk1i;
    for (j = k + m; j < l + (k + m); j += 2) {
      j1 = j + l;
      j2 = j1 + l;
      j3 = j2 + l;
      x0r = a[j] + a[j1];
      x0i = a[j + 1] + a[j1 + 1];
      x1r = a[j] - a[j1];
      x1i = a[j + 1] - a[j1 + 1];
      x2r = a[j2] + a[j3];
      x2i = a[j2 + 1] + a[j3 + 1];
      x3r = a[j2] - a[j3];
      x3i = a[j2 + 1] - a[j3 + 1];
      a[j] = x0r + x2r;
      a[j + 1] = x0i + x2i;
      x0r -= x2r;
      x0i -= x2i;
      a[j2] = -wk2i * x0r - wk2r * x0i;
      a[j2 + 1] = -wk2i * x0i + wk2r * x0r;
      x0r = x1r - x3i;
      x0i = x1i + x3r;
      a[j1] = wk1r * x0r - wk1i * x0i;
      a[j1 + 1] = wk1r * x0i + wk1i * x0r;
      x0r = x1r + x3i;
      x0i = x1i - x3r;
      a[j3] = wk3r * x0r - wk3i * x0i;
      a[j3 + 1] = wk3r * x0i + wk3i * x0r;
    }
  }
}

void RefCftbsub(size_t n, float* a, float* w) {
  size_t j, j1, j2, j3, l;
  float x0r, x0i, x1r, x1i, x2r, x2i, x3r, x3i;

  l = 2;
  if (n > 8) {
    RefCft1st(n, a, w);
    l = 8;
    while ((l << 2) < n) {
      RefCftmdl(n, l, a, w);
      l <<= 2;
    }
  }
  if ((l << 2) == n) {
    for (j = 0; j < l; j += 2) {
      j1 = j + l;
      j2 = j1 + l;
      j3 = j2 + l;
      x0r = a[j] + a[j1];
      x0i = -a[j + 1] - a[j1 + 1];
      x1r = a[j] - a[j1];
      x1i = -a[j + 1] + a[j1 + 1];
      x2r = a[j2] + a[j3];
      x2i = a[j2 + 1] + a[j3 + 1];
      x3r = a[j2] - a[j3];
      x3i = a[j2 + 1] - a[j3 + 1];
      a[j] = x0r + x2r;
      a[j + 1] = x0i - x2i;
      a[j2] = x0r - x2r;
      a[j2 + 1] = x0i + x2i;
      a[j1] = x1r - x3i;
      a[j1 + 1] = x1i - x3r;
      a[j3] = x1r + x3i;
      a[j3 + 1] = x1i + x3r;
    }
  } else {
    for (j = 0; j < l; j += 2) {
      j1 = j + l;
      x0r = a[j] - a[j1];
      x0i = -a[j + 1] + a[j1 + 1];
      a[j] += a[j1];
      a[j + 1] = -a[j + 1] - a[j1 + 1];
      a[j1] = x0r;
      a[j1 + 1] = x0i;
    }
  }
}

// Reference scalar `cftfsub` copied verbatim from fft4g.cc (forward FFT).
void RefCftfsub(size_t n, float* a, float* w) {
  size_t j, j1, j2, j3, l;
  float x0r, x0i, x1r, x1i, x2r, x2i, x3r, x3i;

  l = 2;
  if (n > 8) {
    RefCft1st(n, a, w);
    l = 8;
    while ((l << 2) < n) {
      RefCftmdl(n, l, a, w);
      l <<= 2;
    }
  }
  if ((l << 2) == n) {
    for (j = 0; j < l; j += 2) {
      j1 = j + l;
      j2 = j1 + l;
      j3 = j2 + l;
      x0r = a[j] + a[j1];
      x0i = a[j + 1] + a[j1 + 1];
      x1r = a[j] - a[j1];
      x1i = a[j + 1] - a[j1 + 1];
      x2r = a[j2] + a[j3];
      x2i = a[j2 + 1] + a[j3 + 1];
      x3r = a[j2] - a[j3];
      x3i = a[j2 + 1] - a[j3 + 1];
      a[j] = x0r + x2r;
      a[j + 1] = x0i + x2i;
      a[j2] = x0r - x2r;
      a[j2 + 1] = x0i - x2i;
      a[j1] = x1r - x3i;
      a[j1 + 1] = x1i + x3r;
      a[j3] = x1r + x3i;
      a[j3 + 1] = x1i - x3r;
    }
  } else {
    for (j = 0; j < l; j += 2) {
      j1 = j + l;
      x0r = a[j] - a[j1];
      x0i = a[j + 1] - a[j1 + 1];
      a[j] += a[j1];
      a[j + 1] += a[j1 + 1];
      a[j1] = x0r;
      a[j1 + 1] = x0i;
    }
  }
}

// Deterministic pseudo-random float in [-1, 1).
float Rand(uint32_t* state) {
  *state = *state * 1664525u + 1013904223u;
  return static_cast<int32_t>(*state) * (1.0f / 2147483648.0f);
}

// Reference scalar `rftfsub` / `rftbsub` copied verbatim from fft4g.cc.
void RefRftfsub(size_t n, float* a, size_t nc, float* c) {
  size_t j, k, kk, ks, m;
  float wkr, wki, xr, xi, yr, yi;
  m = n >> 1;
  ks = 2 * nc / m;
  kk = 0;
  for (j = 2; j < m; j += 2) {
    k = n - j;
    kk += ks;
    wkr = 0.5f - c[nc - kk];
    wki = c[kk];
    xr = a[j] - a[k];
    xi = a[j + 1] + a[k + 1];
    yr = wkr * xr - wki * xi;
    yi = wkr * xi + wki * xr;
    a[j] -= yr;
    a[j + 1] -= yi;
    a[k] += yr;
    a[k + 1] -= yi;
  }
}

void RefRftbsub(size_t n, float* a, size_t nc, float* c) {
  size_t j, k, kk, ks, m;
  float wkr, wki, xr, xi, yr, yi;
  a[1] = -a[1];
  m = n >> 1;
  ks = 2 * nc / m;
  kk = 0;
  for (j = 2; j < m; j += 2) {
    k = n - j;
    kk += ks;
    wkr = 0.5f - c[nc - kk];
    wki = c[kk];
    xr = a[j] - a[k];
    xi = a[j + 1] + a[k + 1];
    yr = wkr * xr + wki * xi;
    yi = wkr * xi - wki * xr;
    a[j] -= yr;
    a[j + 1] = yi - a[j + 1];
    a[k] += yr;
    a[k + 1] = yi - a[k + 1];
  }
  a[m + 1] = -a[m + 1];
}

// Initialises `ip`/`w` for a given FFT length by invoking the public scalar
// rdft entry point once (this is what runs the makewt/makect tables).
void InitTables(size_t n, std::vector<size_t>* ip, std::vector<float>* w) {
  ip->assign(2 + static_cast<size_t>(std::sqrt(static_cast<double>(n / 2))) + 4,
             0);
  w->assign(n / 2, 0.0f);
  std::vector<float> scratch(n, 0.0f);
  WebRtc_rdft(n, 1, scratch.data(), ip->data(), w->data());
}

void ExpectCftbsubMatchesScalar(size_t n) {
  std::vector<size_t> ip;
  std::vector<float> w;
  InitTables(n, &ip, &w);

  uint32_t rng = 0xC0FFEEu ^ static_cast<uint32_t>(n);
  std::vector<float> input(n);
  for (size_t i = 0; i < n; ++i) {
    input[i] = Rand(&rng);
  }

  std::vector<float> ref(input);
  std::vector<float> avx(input);

  RefCftbsub(n, ref.data(), w.data());
  cftbsub_AVX2(n, avx.data(), w.data());

  // The radix-2 tail is bit-exact: only adds, subs and sign flips on the same
  // operands in the same order. The radix-4 tail rearranges associativity in
  // the final +/- combinations across SIMD lanes; allow a small ULP-scale
  // tolerance there. Use a relative threshold based on input magnitude.
  for (size_t i = 0; i < n; ++i) {
    const float tol =
        4.0f * std::numeric_limits<float>::epsilon() *
        (1.0f + std::abs(ref[i])) * static_cast<float>(n);
    EXPECT_NEAR(ref[i], avx[i], tol)
        << "n=" << n << " idx=" << i;
  }
}

class OouraFft4gAvx2Test : public ::testing::TestWithParam<size_t> {};

TEST_P(OouraFft4gAvx2Test, MatchesScalarReference) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2)) {
    GTEST_SKIP() << "AVX2 not supported by host CPU.";
  }
  ExpectCftbsubMatchesScalar(GetParam());
}

// Covers:
//   n = 4, 8     -> tiny scalar-fallback paths (no cft1st/cftmdl).
//   n = 16, 32   -> radix-4 tail with smallest vector trip count.
//   n = 64       -> radix-2 tail (l == 32).
//   n = 128      -> radix-4 tail (l == 32).
//   n = 256      -> radix-2 tail (l == 128), the NS / VAD production size.
//   n = 512      -> radix-4 tail (l == 128).
//   n = 1024     -> radix-2 tail (l == 512).
INSTANTIATE_TEST_SUITE_P(All,
                         OouraFft4gAvx2Test,
                         ::testing::Values<size_t>(4,
                                                   8,
                                                   16,
                                                   32,
                                                   64,
                                                   128,
                                                   256,
                                                   512,
                                                   1024));

// ---------------------------------------------------------------------------
// cftfsub_AVX2 vs scalar reference.
// ---------------------------------------------------------------------------

void ExpectCftfsubMatchesScalar(size_t n) {
  std::vector<size_t> ip;
  std::vector<float> w;
  InitTables(n, &ip, &w);

  uint32_t rng = 0xFEEDFACEu ^ static_cast<uint32_t>(n);
  std::vector<float> input(n);
  for (size_t i = 0; i < n; ++i) {
    input[i] = Rand(&rng);
  }

  std::vector<float> ref(input);
  std::vector<float> avx(input);

  RefCftfsub(n, ref.data(), w.data());
  cftfsub_AVX2(n, avx.data(), w.data());

  for (size_t i = 0; i < n; ++i) {
    const float tol =
        4.0f * std::numeric_limits<float>::epsilon() *
        (1.0f + std::abs(ref[i])) * static_cast<float>(n);
    EXPECT_NEAR(ref[i], avx[i], tol)
        << "n=" << n << " idx=" << i;
  }
}

class OouraFft4gAvx2ForwardTest : public ::testing::TestWithParam<size_t> {};

TEST_P(OouraFft4gAvx2ForwardTest, MatchesScalarReference) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2)) {
    GTEST_SKIP() << "AVX2 not supported by host CPU.";
  }
  ExpectCftfsubMatchesScalar(GetParam());
}

INSTANTIATE_TEST_SUITE_P(All,
                         OouraFft4gAvx2ForwardTest,
                         ::testing::Values<size_t>(4,
                                                   8,
                                                   16,
                                                   32,
                                                   64,
                                                   128,
                                                   256,
                                                   512,
                                                   1024));

// Sanity check that the AVX2 cftbsub plays correctly inside a full inverse
// rdft. We construct the inverse by running a forward WebRtc_rdft and then
// the scalar inverse, comparing recovery of the original time-domain signal
// (scaled by n/2, since WebRtc_rdft omits the 2/n normalisation). The full
// scalar-vs-AVX2 cftbsub equivalence is already covered above; this guards
// against any mistake in the data layout assumed by cftbsub_AVX2.
TEST(OouraFft4gAvx2RoundtripTest, ForwardInverseRecovers) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2)) {
    GTEST_SKIP() << "AVX2 not supported by host CPU.";
  }
  for (size_t n : {64u, 128u, 256u, 512u, 1024u}) {
    std::vector<size_t> ip;
    std::vector<float> w;
    InitTables(n, &ip, &w);

    uint32_t rng = 0xBADF00Du ^ static_cast<uint32_t>(n);
    std::vector<float> original(n);
    for (size_t i = 0; i < n; ++i) {
      original[i] = Rand(&rng);
    }

    std::vector<float> a(original);
    WebRtc_rdft(n, 1, a.data(), ip.data(), w.data());
    WebRtc_rdft(n, -1, a.data(), ip.data(), w.data());

    const float scale = n / 2.0f;
    for (size_t i = 0; i < n; ++i) {
      EXPECT_NEAR(original[i] * scale, a[i], 1e-3f * scale)
          << "n=" << n << " idx=" << i;
    }
  }
}

// ---------------------------------------------------------------------------
// rftfsub / rftbsub AVX2 vs scalar reference.
// ---------------------------------------------------------------------------

void ExpectRftsubMatchesScalar(size_t n, bool forward) {
  std::vector<size_t> ip;
  std::vector<float> w;
  InitTables(n, &ip, &w);
  // c is the cosine sub-table, starting at w + nw, where nw = n/4 by
  // construction here (InitTables runs WebRtc_rdft once with this n, so the
  // tables are sized exactly for n).
  const size_t nw = n / 4;
  const size_t nc = n / 4;
  float* c = w.data() + nw;

  uint32_t rng = 0xDECAFu ^ static_cast<uint32_t>(n) ^ (forward ? 0 : 1);
  std::vector<float> input(n);
  for (size_t i = 0; i < n; ++i) {
    input[i] = Rand(&rng);
  }

  std::vector<float> ref(input);
  std::vector<float> avx(input);

  if (forward) {
    RefRftfsub(n, ref.data(), nc, c);
    rftfsub_AVX2(n, avx.data(), nc, c);
  } else {
    RefRftbsub(n, ref.data(), nc, c);
    rftbsub_AVX2(n, avx.data(), nc, c);
  }

  for (size_t i = 0; i < n; ++i) {
    const float tol =
        4.0f * std::numeric_limits<float>::epsilon() *
        (1.0f + std::abs(ref[i])) * static_cast<float>(n);
    EXPECT_NEAR(ref[i], avx[i], tol)
        << "n=" << n << " idx=" << i << " forward=" << forward;
  }
}

class OouraRftsubAvx2Test : public ::testing::TestWithParam<size_t> {};

TEST_P(OouraRftsubAvx2Test, RftfsubMatchesScalar) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2)) {
    GTEST_SKIP() << "AVX2 not supported by host CPU.";
  }
  ExpectRftsubMatchesScalar(GetParam(), /*forward=*/true);
}

TEST_P(OouraRftsubAvx2Test, RftbsubMatchesScalar) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2)) {
    GTEST_SKIP() << "AVX2 not supported by host CPU.";
  }
  ExpectRftsubMatchesScalar(GetParam(), /*forward=*/false);
}

// Covers:
//   n = 8       -> tiny scalar-only path (m = 4, only j = 2 iteration).
//   n = 16      -> still pre-vector (m = 8, j = 2, 4, 6 → first batch needs
//                  j+8 <= m = 8, so vector loop never fires).
//   n = 32      -> first n where the vector path runs (m = 16, batch j = 2
//                  with j+8 == 10 <= 16).
//   n = 64, 128, 256, 512, 1024 -> production sizes.
INSTANTIATE_TEST_SUITE_P(All,
                         OouraRftsubAvx2Test,
                         ::testing::Values<size_t>(8,
                                                   16,
                                                   32,
                                                   64,
                                                   128,
                                                   256,
                                                   512,
                                                   1024));

}  // namespace
}  // namespace webrtc

#endif  // WEBRTC_ARCH_X86_FAMILY
