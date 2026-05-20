/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "common_audio/third_party/ooura/fft_size_128/ooura_fft.h"

#include <array>
#include <cmath>
#include <cstdint>
#include <random>

#include "rtc_base/cpu_info.h"
#include "rtc_base/system/arch.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

#if defined(WEBRTC_ARCH_X86_FAMILY)

constexpr size_t kN = 128;

// Per-element tolerance scaled by FFT length, mirroring the bound used by
// the size-256 AVX2 tests. AVX2 reorders associative sums vs. SSE2 (and
// FMA fuses two operations) so exact bit-equality is not expected, but
// the absolute deviation stays well under a few ULPs of the largest
// in-band magnitude.
constexpr float kEps = 4.0f * 1.1920929e-7f;

std::array<float, kN> MakeSeed(uint32_t seed) {
  std::mt19937 rng(seed);
  std::uniform_real_distribution<float> dist(-1.0f, 1.0f);
  std::array<float, kN> a{};
  for (size_t i = 0; i < kN; ++i) {
    a[i] = dist(rng);
  }
  return a;
}

void ExpectClose(const std::array<float, kN>& got,
                 const std::array<float, kN>& ref) {
  float ref_max = 0.0f;
  for (float v : ref) {
    ref_max = std::max(ref_max, std::abs(v));
  }
  const float tol = kEps * (1.0f + ref_max) * static_cast<float>(kN);
  for (size_t i = 0; i < kN; ++i) {
    EXPECT_NEAR(got[i], ref[i], tol) << "i=" << i;
  }
}

// Direct kernel test: AVX2 cft1st_128 must match SSE2 cft1st_128 on the
// same input.
TEST(OouraFft128Avx2Test, Cft1stMatchesSse2) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2) ||
      !cpu_info::Supports(cpu_info::ISA::kFMA3)) {
    GTEST_SKIP() << "Host does not support AVX2 + FMA";
  }
  for (uint32_t seed = 1; seed <= 5; ++seed) {
    std::array<float, kN> a_sse = MakeSeed(seed);
    std::array<float, kN> a_avx = a_sse;
    cft1st_128_SSE2(a_sse.data());
    cft1st_128_AVX2(a_avx.data());
    ExpectClose(a_avx, a_sse);
  }
}

// `cftmdl_128` consumes `cft1st_128`'s output; feed both implementations
// the same post-cft1st state so we isolate the cftmdl kernel correctness.
TEST(OouraFft128Avx2Test, CftmdlMatchesSse2) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2) ||
      !cpu_info::Supports(cpu_info::ISA::kFMA3)) {
    GTEST_SKIP() << "Host does not support AVX2 + FMA";
  }
  for (uint32_t seed = 1; seed <= 5; ++seed) {
    std::array<float, kN> warm = MakeSeed(seed);
    cft1st_128_SSE2(warm.data());

    std::array<float, kN> a_sse = warm;
    std::array<float, kN> a_avx = warm;
    cftmdl_128_SSE2(a_sse.data());
    cftmdl_128_AVX2(a_avx.data());
    ExpectClose(a_avx, a_sse);
  }
}

// rftfsub / rftbsub operate on data after the full forward / inverse
// cft stages. Seed them with realistic post-cft state by running the
// SSE2 forward FFT prefix.
TEST(OouraFft128Avx2Test, RftfsubMatchesSse2) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2) ||
      !cpu_info::Supports(cpu_info::ISA::kFMA3)) {
    GTEST_SKIP() << "Host does not support AVX2 + FMA";
  }
  for (uint32_t seed = 1; seed <= 5; ++seed) {
    std::array<float, kN> warm = MakeSeed(seed);
    cft1st_128_SSE2(warm.data());
    cftmdl_128_SSE2(warm.data());

    std::array<float, kN> a_sse = warm;
    std::array<float, kN> a_avx = warm;
    rftfsub_128_SSE2(a_sse.data());
    rftfsub_128_AVX2(a_avx.data());
    ExpectClose(a_avx, a_sse);
  }
}

TEST(OouraFft128Avx2Test, RftbsubMatchesSse2) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2) ||
      !cpu_info::Supports(cpu_info::ISA::kFMA3)) {
    GTEST_SKIP() << "Host does not support AVX2 + FMA";
  }
  for (uint32_t seed = 1; seed <= 5; ++seed) {
    std::array<float, kN> warm = MakeSeed(seed);
    cft1st_128_SSE2(warm.data());
    cftmdl_128_SSE2(warm.data());

    std::array<float, kN> a_sse = warm;
    std::array<float, kN> a_avx = warm;
    rftbsub_128_SSE2(a_sse.data());
    rftbsub_128_AVX2(a_avx.data());
    ExpectClose(a_avx, a_sse);
  }
}

// End-to-end: full forward FFT via OouraFft with AVX2 enabled must match
// the SSE2-only baseline.
TEST(OouraFft128Avx2Test, FftMatchesSse2) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2) ||
      !cpu_info::Supports(cpu_info::ISA::kFMA3)) {
    GTEST_SKIP() << "Host does not support AVX2 + FMA";
  }
  for (uint32_t seed = 1; seed <= 5; ++seed) {
    std::array<float, kN> a_sse = MakeSeed(seed);
    std::array<float, kN> a_avx = a_sse;

    OouraFft_SetUseAvx2(false);
    OouraFft sse_fft(/*sse2_available=*/true);
    sse_fft.Fft(a_sse.data());

    OouraFft_SetUseAvx2(true);
    OouraFft avx_fft(/*sse2_available=*/true);
    avx_fft.Fft(a_avx.data());

    ExpectClose(a_avx, a_sse);
  }
}

// Round-trip: forward then inverse with AVX2 enabled must recover the
// input up to the 1/(n/2) normalisation that the Ooura form expects.
TEST(OouraFft128Avx2Test, ForwardInverseRoundtrip) {
  if (!cpu_info::Supports(cpu_info::ISA::kAVX2) ||
      !cpu_info::Supports(cpu_info::ISA::kFMA3)) {
    GTEST_SKIP() << "Host does not support AVX2 + FMA";
  }
  std::array<float, kN> seed = MakeSeed(42);
  std::array<float, kN> a = seed;

  OouraFft_SetUseAvx2(true);
  OouraFft fft(/*sse2_available=*/true);
  fft.Fft(a.data());
  fft.InverseFft(a.data());

  // InverseFft omits the 1/(n/2) factor (Ooura convention). Apply here.
  const float scale = 2.0f / static_cast<float>(kN);
  for (float& v : a) {
    v *= scale;
  }
  ExpectClose(a, seed);
}

#endif  // defined(WEBRTC_ARCH_X86_FAMILY)

}  // namespace
}  // namespace webrtc
