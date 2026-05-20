/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

// Periodic-call workload for `OouraFft::Fft`. Designed for A/B power and
// CPU measurements between the SSE2 baseline and the AVX2 path on x86,
// mirroring the size-256 `rdft_perf_runner`.
//
// Every `--period_us` microseconds the runner performs `--calls_per_tick`
// 128-point forward FFTs (or forward+inverse round-trips with
// `--roundtrip=true`) and records the time spent. After `--duration_s`
// seconds it prints avg/p50/p95/p99/max per-tick FFT time and the wake-up
// jitter distribution.
//
// Examples:
//   ooura_fft_128_perf_runner --duration_s=15 --mode=sse2
//   ooura_fft_128_perf_runner --duration_s=15 --mode=avx2
//   ooura_fft_128_perf_runner --duration_s=15 --mode=avx2 --calls_per_tick=32

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

#if defined(_WIN32)
#include <malloc.h>
#endif

#include "absl/flags/flag.h"
#include "absl/flags/parse.h"
#include "common_audio/third_party/ooura/fft_size_128/ooura_fft.h"

ABSL_FLAG(int, duration_s, 10, "Test duration in seconds.");
ABSL_FLAG(int, period_us, 20000, "Tick period in microseconds (20000 = 20ms).");
ABSL_FLAG(int, calls_per_tick, 1, "Number of OouraFft::Fft calls per tick.");
ABSL_FLAG(std::string,
          mode,
          "auto",
          "FFT path selection: 'sse2', 'avx2', or 'auto' (env var + CPU "
          "detection).");
ABSL_FLAG(bool,
          roundtrip,
          false,
          "If true, alternate forward and inverse FFTs (doubles work per "
          "tick).");

namespace {

constexpr int kN = 128;

double Percentile(std::vector<int64_t>* samples, double pct) {
  if (samples->empty()) {
    return 0.0;
  }
  const size_t idx = std::min(
      samples->size() - 1,
      static_cast<size_t>(pct / 100.0 * (samples->size() - 1)));
  std::nth_element(samples->begin(), samples->begin() + idx, samples->end());
  return static_cast<double>((*samples)[idx]);
}

// 32-byte-aligned float buffer so AVX2 256-bit loads/stores never cross a
// cache line.
class AlignedFloats {
 public:
  explicit AlignedFloats(size_t n) : size_(n) {
    const size_t bytes = n * sizeof(float);
#if defined(_WIN32)
    data_ = static_cast<float*>(_aligned_malloc(bytes, 32));
#else
    if (posix_memalign(reinterpret_cast<void**>(&data_), 32, bytes) != 0) {
      data_ = nullptr;
    }
#endif
  }
  ~AlignedFloats() {
#if defined(_WIN32)
    _aligned_free(data_);
#else
    std::free(data_);
#endif
  }
  AlignedFloats(const AlignedFloats&) = delete;
  AlignedFloats& operator=(const AlignedFloats&) = delete;

  float* data() { return data_; }
  size_t size() const { return size_; }

 private:
  float* data_ = nullptr;
  size_t size_ = 0;
};

}  // namespace

int main(int argc, char** argv) {
  absl::ParseCommandLine(argc, argv);

  const int duration_s = absl::GetFlag(FLAGS_duration_s);
  const int period_us = absl::GetFlag(FLAGS_period_us);
  const int calls_per_tick = absl::GetFlag(FLAGS_calls_per_tick);
  const std::string mode = absl::GetFlag(FLAGS_mode);
  const bool roundtrip = absl::GetFlag(FLAGS_roundtrip);

  if (duration_s <= 0 || period_us <= 0 || calls_per_tick <= 0) {
    std::fprintf(stderr,
                 "Invalid flags. Need duration_s>0, period_us>0, "
                 "calls_per_tick>0. Got duration_s=%d period_us=%d "
                 "calls_per_tick=%d\n",
                 duration_s, period_us, calls_per_tick);
    return 1;
  }

  if (mode == "sse2") {
    webrtc::OouraFft_SetUseAvx2(false);
  } else if (mode == "avx2") {
    webrtc::OouraFft_SetUseAvx2(true);
  } else if (mode != "auto") {
    std::fprintf(stderr,
                 "Invalid --mode='%s'. Use sse2, avx2, or auto.\n",
                 mode.c_str());
    return 1;
  }

  // Construct the FFT after the mode is set so `use_avx2_` is captured at
  // construction time, matching production behaviour.
  webrtc::OouraFft fft(/*sse2_available=*/true);
  const bool effective_avx2 = webrtc::OouraFft_GetUseAvx2();
  std::printf("ooura_fft_128_perf_runner: duration=%ds period=%dus n=%d "
              "calls_per_tick=%d roundtrip=%d mode=%s effective_avx2=%d\n",
              duration_s, period_us, kN, calls_per_tick, roundtrip ? 1 : 0,
              mode.c_str(), effective_avx2 ? 1 : 0);

  // Seed input: mix of sinusoids, deterministic.
  AlignedFloats seed(static_cast<size_t>(kN));
  for (int i = 0; i < kN; ++i) {
    const float t = static_cast<float>(i) / static_cast<float>(kN);
    seed.data()[i] =
        0.5f * std::sin(2.0f * 3.14159265358979323846f * 3.0f * t) +
        0.3f * std::sin(2.0f * 3.14159265358979323846f * 17.0f * t) +
        0.1f * std::sin(2.0f * 3.14159265358979323846f * 53.0f * t);
  }
  AlignedFloats a(static_cast<size_t>(kN));

  // Warm-up.
  std::memcpy(a.data(), seed.data(), kN * sizeof(float));
  fft.Fft(a.data());

  using clock = std::chrono::steady_clock;
  const auto tick_period = std::chrono::microseconds(period_us);
  const auto start = clock::now();
  const auto deadline = start + std::chrono::seconds(duration_s);

  std::vector<int64_t> per_tick_ns;
  std::vector<int64_t> jitter_ns;
  per_tick_ns.reserve(static_cast<size_t>(duration_s) * 1000000u /
                          static_cast<size_t>(period_us) +
                      1);
  jitter_ns.reserve(per_tick_ns.capacity());

  double sink = 0.0;
  int64_t ticks = 0;
  int64_t missed = 0;

  auto next_tick = start;
  while (clock::now() < deadline) {
    std::this_thread::sleep_until(next_tick);

    const auto wake = clock::now();
    jitter_ns.push_back(
        std::chrono::duration_cast<std::chrono::nanoseconds>(wake - next_tick)
            .count());

    const auto work_start = clock::now();
    for (int c = 0; c < calls_per_tick; ++c) {
      std::memcpy(a.data(), seed.data(), kN * sizeof(float));
      fft.Fft(a.data());
      if (roundtrip) {
        fft.InverseFft(a.data());
      }
      sink += static_cast<double>(a.data()[0]) +
              static_cast<double>(a.data()[kN / 2]);
    }
    const auto work_end = clock::now();
    per_tick_ns.push_back(
        std::chrono::duration_cast<std::chrono::nanoseconds>(work_end -
                                                             work_start)
            .count());

    ++ticks;
    next_tick += tick_period;
    while (next_tick < clock::now()) {
      next_tick += tick_period;
      ++missed;
    }
  }

  auto sum_ns = [](const std::vector<int64_t>& v) {
    int64_t s = 0;
    for (int64_t x : v) {
      s += x;
    }
    return s;
  };

  const int64_t total_ns = sum_ns(per_tick_ns);
  const double avg_us = per_tick_ns.empty()
                            ? 0.0
                            : static_cast<double>(total_ns) /
                                  per_tick_ns.size() / 1000.0;
  std::vector<int64_t> per_tick_sorted = per_tick_ns;
  const double p50_us = Percentile(&per_tick_sorted, 50.0) / 1000.0;
  const double p95_us = Percentile(&per_tick_sorted, 95.0) / 1000.0;
  const double p99_us = Percentile(&per_tick_sorted, 99.0) / 1000.0;
  const double max_us =
      per_tick_ns.empty()
          ? 0.0
          : static_cast<double>(*std::max_element(per_tick_ns.begin(),
                                                  per_tick_ns.end())) /
                1000.0;

  std::vector<int64_t> jitter_sorted = jitter_ns;
  const double jit_p50 = Percentile(&jitter_sorted, 50.0) / 1000.0;
  const double jit_p99 = Percentile(&jitter_sorted, 99.0) / 1000.0;
  const double jit_max =
      jitter_ns.empty()
          ? 0.0
          : static_cast<double>(*std::max_element(jitter_ns.begin(),
                                                  jitter_ns.end())) /
                1000.0;

  const double wall_s =
      std::chrono::duration<double>(clock::now() - start).count();
  const double work_s = static_cast<double>(total_ns) / 1e9;
  const double duty = wall_s > 0 ? work_s / wall_s : 0.0;

  std::printf("--- Results ---\n"
              "ticks                 : %lld\n"
              "missed tick slots     : %lld\n"
              "wall clock            : %.3f s\n"
              "total FFT work        : %.3f s (%.2f%% duty cycle)\n"
              "per-tick FFT time us  : avg=%.2f p50=%.2f p95=%.2f p99=%.2f "
              "max=%.2f\n"
              "wake-up jitter us     : p50=%.2f p99=%.2f max=%.2f\n"
              "sink (do-not-elide)   : %f\n",
              static_cast<long long>(ticks), static_cast<long long>(missed),
              wall_s, work_s, 100.0 * duty, avg_us, p50_us, p95_us, p99_us,
              max_us, jit_p50, jit_p99, jit_max, sink);

  return 0;
}
