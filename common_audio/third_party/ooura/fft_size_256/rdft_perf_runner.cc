/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the ../../../LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

// Periodic-call workload for `WebRtc_rdft`. Designed for A/B power and CPU
// measurements between the scalar and AVX2 paths.
//
// Behaviour:
//   * Every `--period_us` microseconds (default 20000 = 20 ms) the runner
//     performs `--calls_per_tick` `WebRtc_rdft` calls (one forward FFT each).
//   * Runs for `--duration_s` seconds, then prints timing statistics.
//   * `--mode` selects scalar/AVX2/auto and is forwarded to
//     `WebRtc_rdft_SetUseAvx2` (or left at default for "auto").
//
// Examples:
//   rdft_perf_runner --duration_s=60 --mode=scalar
//   rdft_perf_runner --duration_s=60 --mode=avx2
//   rdft_perf_runner --duration_s=60 --mode=avx2 --n=256 --calls_per_tick=4

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>
#include <vector>

#include "absl/flags/flag.h"
#include "absl/flags/parse.h"
#include "common_audio/third_party/ooura/fft_size_256/fft4g.h"

ABSL_FLAG(int, duration_s, 10, "Test duration in seconds.");
ABSL_FLAG(int, period_us, 20000, "Tick period in microseconds (20000 = 20ms).");
ABSL_FLAG(int, n, 256, "FFT size (power of two, >= 4).");
ABSL_FLAG(int, calls_per_tick, 1, "Number of WebRtc_rdft calls per tick.");
ABSL_FLAG(std::string,
          mode,
          "auto",
          "FFT path selection: 'scalar', 'avx2', or 'auto' (env var + CPU "
          "detection).");
ABSL_FLAG(bool,
          roundtrip,
          false,
          "If true, alternate forward and inverse FFTs (doubles work per "
          "tick).");

namespace {

bool IsPowerOfTwo(int x) {
  return x > 0 && (x & (x - 1)) == 0;
}

double Percentile(std::vector<int64_t>* samples, double pct) {
  if (samples->empty()) {
    return 0.0;
  }
  const size_t idx = std::min(samples->size() - 1,
                              static_cast<size_t>(pct / 100.0 *
                                                  (samples->size() - 1)));
  std::nth_element(samples->begin(), samples->begin() + idx, samples->end());
  return static_cast<double>((*samples)[idx]);
}

}  // namespace

int main(int argc, char** argv) {
  absl::ParseCommandLine(argc, argv);

  const int duration_s = absl::GetFlag(FLAGS_duration_s);
  const int period_us = absl::GetFlag(FLAGS_period_us);
  const int n = absl::GetFlag(FLAGS_n);
  const int calls_per_tick = absl::GetFlag(FLAGS_calls_per_tick);
  const std::string mode = absl::GetFlag(FLAGS_mode);
  const bool roundtrip = absl::GetFlag(FLAGS_roundtrip);

  if (duration_s <= 0 || period_us <= 0 || calls_per_tick <= 0 ||
      !IsPowerOfTwo(n) || n < 4) {
    std::fprintf(stderr,
                 "Invalid flags. Need duration_s>0, period_us>0, "
                 "calls_per_tick>0, n power-of-two >= 4. Got "
                 "duration_s=%d period_us=%d calls_per_tick=%d n=%d\n",
                 duration_s, period_us, calls_per_tick, n);
    return 1;
  }

  if (mode == "scalar") {
    webrtc::WebRtc_rdft_SetUseAvx2(false);
  } else if (mode == "avx2") {
    webrtc::WebRtc_rdft_SetUseAvx2(true);
  } else if (mode != "auto") {
    std::fprintf(stderr,
                 "Invalid --mode='%s'. Use scalar, avx2, or auto.\n",
                 mode.c_str());
    return 1;
  }

  // Ooura scratch buffers: ip[0..(2 + sqrt(n/2))] and w[n/2].
  const size_t ip_len = 2 + static_cast<size_t>(std::sqrt(n / 2.0)) + 8;
  std::vector<size_t> ip(ip_len, 0);
  std::vector<float> w(static_cast<size_t>(n), 0.0f);

  // Seed input. Each tick we reset to the same buffer so the inverse
  // round-trip starts from a known state.
  std::vector<float> seed(static_cast<size_t>(n));
  for (int i = 0; i < n; ++i) {
    // Mix of a few sinusoids to keep the spectrum non-trivial.
    const float t = static_cast<float>(i) / static_cast<float>(n);
    seed[i] = 0.5f * std::sin(2.0f * 3.14159265358979323846f * 3.0f * t) +
              0.3f * std::sin(2.0f * 3.14159265358979323846f * 17.0f * t) +
              0.1f * std::sin(2.0f * 3.14159265358979323846f * 53.0f * t);
  }

  std::vector<float> a(static_cast<size_t>(n));

  // Warm-up: prime the cos/sin tables (which mutate ip[0..1] and w[]).
  a = seed;
  webrtc::WebRtc_rdft(n, 1, a.data(), ip.data(), w.data());

  const bool effective_avx2 = webrtc::WebRtc_rdft_GetUseAvx2();
  std::printf("rdft_perf_runner: duration=%ds period=%dus n=%d "
              "calls_per_tick=%d roundtrip=%d mode=%s effective_avx2=%d\n",
              duration_s, period_us, n, calls_per_tick, roundtrip ? 1 : 0,
              mode.c_str(), effective_avx2 ? 1 : 0);

  using clock = std::chrono::steady_clock;
  const auto tick_period = std::chrono::microseconds(period_us);
  const auto start = clock::now();
  const auto deadline = start + std::chrono::seconds(duration_s);

  std::vector<int64_t> per_tick_ns;
  std::vector<int64_t> jitter_ns;
  per_tick_ns.reserve(
      static_cast<size_t>(duration_s) * 1000000u / static_cast<size_t>(period_us) +
      1);
  jitter_ns.reserve(per_tick_ns.capacity());

  // Track a couple of result accumulators so the compiler cannot elide work.
  double sink = 0.0;
  int64_t ticks = 0;
  int64_t missed = 0;

  auto next_tick = start;
  while (clock::now() < deadline) {
    std::this_thread::sleep_until(next_tick);

    const auto wake = clock::now();
    const int64_t jit =
        std::chrono::duration_cast<std::chrono::nanoseconds>(wake - next_tick)
            .count();
    jitter_ns.push_back(jit);

    const auto work_start = clock::now();
    for (int c = 0; c < calls_per_tick; ++c) {
      a = seed;
      webrtc::WebRtc_rdft(n, 1, a.data(), ip.data(), w.data());
      if (roundtrip) {
        webrtc::WebRtc_rdft(n, -1, a.data(), ip.data(), w.data());
      }
      sink += static_cast<double>(a[0]) + static_cast<double>(a[n / 2]);
    }
    const auto work_end = clock::now();
    per_tick_ns.push_back(
        std::chrono::duration_cast<std::chrono::nanoseconds>(work_end -
                                                             work_start)
            .count());

    ++ticks;
    next_tick += tick_period;
    // If we have fallen behind (work + jitter exceeded the period), skip
    // ahead instead of running back-to-back to preserve the 20ms cadence.
    while (next_tick < clock::now()) {
      next_tick += tick_period;
      ++missed;
    }
  }

  // Report.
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
  const double max_us = per_tick_ns.empty()
                            ? 0.0
                            : *std::max_element(per_tick_ns.begin(),
                                                per_tick_ns.end()) /
                                  1000.0;

  std::vector<int64_t> jitter_sorted = jitter_ns;
  const double jit_p50_us = Percentile(&jitter_sorted, 50.0) / 1000.0;
  const double jit_p99_us = Percentile(&jitter_sorted, 99.0) / 1000.0;
  const double jit_max_us = jitter_ns.empty()
                                ? 0.0
                                : *std::max_element(jitter_ns.begin(),
                                                    jitter_ns.end()) /
                                      1000.0;

  const double wall_s =
      std::chrono::duration_cast<std::chrono::duration<double>>(clock::now() -
                                                                start)
          .count();
  const double duty_pct =
      wall_s > 0.0 ? 100.0 * (total_ns / 1e9) / wall_s : 0.0;

  std::printf("--- Results ---\n");
  std::printf("ticks                 : %lld\n",
              static_cast<long long>(ticks));
  std::printf("missed tick slots     : %lld\n",
              static_cast<long long>(missed));
  std::printf("wall clock            : %.3f s\n", wall_s);
  std::printf("total FFT work        : %.3f s (%.2f%% duty cycle)\n",
              total_ns / 1e9, duty_pct);
  std::printf("per-tick FFT time us  : avg=%.2f p50=%.2f p95=%.2f p99=%.2f "
              "max=%.2f\n",
              avg_us, p50_us, p95_us, p99_us, max_us);
  std::printf("wake-up jitter us     : p50=%.2f p99=%.2f max=%.2f\n",
              jit_p50_us, jit_p99_us, jit_max_us);
  std::printf("sink (do-not-elide)   : %g\n", sink);
  return 0;
}
