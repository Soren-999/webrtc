/*
 *  Copyright 2015 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_base/rate_tracker.h"

#include <cstddef>
#include <cstdint>

#include "api/units/time_delta.h"
#include "system_wrappers/include/clock.h"
#include "test/gtest.h"

namespace webrtc {
namespace {
constexpr TimeDelta kBucketInterval = TimeDelta::Millis(100);
constexpr size_t kBucketCount = 10u;

TEST(RateTrackerTest, Test30FPS) {
  webrtc::SimulatedClock clock(0);
  RateTracker tracker(&clock, kBucketInterval, kBucketCount);

  for (int i = 0; i < 300; ++i) {
    tracker.AddSamples(1);
    clock.AdvanceTime(TimeDelta::Millis(33));
    if (i % 3 == 0) {
      clock.AdvanceTime(TimeDelta::Millis(1));
    }
  }
  EXPECT_DOUBLE_EQ(30.0, tracker.ComputeRateForInterval(50000));
}

TEST(RateTrackerTest, Test60FPS) {
  webrtc::SimulatedClock clock(0);
  RateTracker tracker(&clock, kBucketInterval, kBucketCount);

  for (int i = 0; i < 300; ++i) {
    tracker.AddSamples(1);
    clock.AdvanceTime(TimeDelta::Millis(16));
    if (i % 3 != 0) {
      clock.AdvanceTime(TimeDelta::Millis(1));
    }
  }
  EXPECT_DOUBLE_EQ(60.0, tracker.ComputeRateForInterval(1000));
}

TEST(RateTrackerTest, TestRateTrackerBasics) {
  webrtc::SimulatedClock clock(0);
  RateTracker tracker(&clock, kBucketInterval, kBucketCount);
  EXPECT_DOUBLE_EQ(0.0, tracker.ComputeRateForInterval(1000));

  // Add a sample.
  tracker.AddSamples(1234);
  // Advance the clock by less than one bucket interval (no rate returned).
  clock.AdvanceTime(kBucketInterval - TimeDelta::Millis(1));
  EXPECT_DOUBLE_EQ(0.0, tracker.ComputeRate());
  // Advance the clock by 100 ms (one bucket interval).
  clock.AdvanceTime(TimeDelta::Millis(1));
  EXPECT_DOUBLE_EQ(12340.0, tracker.ComputeRateForInterval(1000));
  EXPECT_DOUBLE_EQ(12340.0, tracker.ComputeRate());
  EXPECT_EQ(1234U, tracker.TotalSampleCount());
  EXPECT_DOUBLE_EQ(12340.0, tracker.ComputeTotalRate());

  // Repeat.
  tracker.AddSamples(1234);
  clock.AdvanceTime(TimeDelta::Millis(100));
  EXPECT_DOUBLE_EQ(12340.0, tracker.ComputeRateForInterval(1000));
  EXPECT_DOUBLE_EQ(12340.0, tracker.ComputeRate());
  EXPECT_EQ(1234U * 2, tracker.TotalSampleCount());
  EXPECT_DOUBLE_EQ(12340.0, tracker.ComputeTotalRate());

  // Advance the clock by 800 ms, so we've elapsed a full second.
  // units_second should now be filled in properly.
  clock.AdvanceTime(TimeDelta::Millis(800));
  EXPECT_DOUBLE_EQ(1234.0 * 2.0, tracker.ComputeRateForInterval(1000));
  EXPECT_DOUBLE_EQ(1234.0 * 2.0, tracker.ComputeRate());
  EXPECT_EQ(1234U * 2, tracker.TotalSampleCount());
  EXPECT_DOUBLE_EQ(1234.0 * 2.0, tracker.ComputeTotalRate());

  // Poll the tracker again immediately. The reported rate should stay the same.
  EXPECT_DOUBLE_EQ(1234.0 * 2.0, tracker.ComputeRateForInterval(1000));
  EXPECT_DOUBLE_EQ(1234.0 * 2.0, tracker.ComputeRate());
  EXPECT_EQ(1234U * 2, tracker.TotalSampleCount());
  EXPECT_DOUBLE_EQ(1234.0 * 2.0, tracker.ComputeTotalRate());

  // Do nothing and advance by a second. We should drop down to zero.
  clock.AdvanceTime(TimeDelta::Millis(1000));
  EXPECT_DOUBLE_EQ(0.0, tracker.ComputeRateForInterval(1000));
  EXPECT_DOUBLE_EQ(0.0, tracker.ComputeRate());
  EXPECT_EQ(1234U * 2, tracker.TotalSampleCount());
  EXPECT_DOUBLE_EQ(1234.0, tracker.ComputeTotalRate());

  // Send a bunch of data at a constant rate for 5.5 "seconds".
  // We should report the rate properly.
  for (int i = 0; i < 5500; i += 100) {
    tracker.AddSamples(9876U);
    clock.AdvanceTime(TimeDelta::Millis(100));
  }
  EXPECT_DOUBLE_EQ(9876.0 * 10.0, tracker.ComputeRateForInterval(1000));
  EXPECT_DOUBLE_EQ(9876.0 * 10.0, tracker.ComputeRate());
  EXPECT_EQ(1234U * 2 + 9876U * 55, tracker.TotalSampleCount());
  EXPECT_DOUBLE_EQ((1234.0 * 2.0 + 9876.0 * 55.0) / 7.5,
                   tracker.ComputeTotalRate());

  // Advance the clock by 500 ms. Since we sent nothing over this half-second,
  // the reported rate should be reduced by half.
  clock.AdvanceTime(TimeDelta::Millis(500));
  EXPECT_DOUBLE_EQ(9876.0 * 5.0, tracker.ComputeRateForInterval(1000));
  EXPECT_DOUBLE_EQ(9876.0 * 5.0, tracker.ComputeRate());
  EXPECT_EQ(1234U * 2 + 9876U * 55, tracker.TotalSampleCount());
  EXPECT_DOUBLE_EQ((1234.0 * 2.0 + 9876.0 * 55.0) / 8.0,
                   tracker.ComputeTotalRate());

  // Rate over the last half second should be zero.
  EXPECT_DOUBLE_EQ(0.0, tracker.ComputeRateForInterval(500));
}

TEST(RateTrackerTest, TestLongPeriodBetweenSamples) {
  webrtc::SimulatedClock clock(0);
  RateTracker tracker(&clock, kBucketInterval, kBucketCount);
  tracker.AddSamples(1);
  clock.AdvanceTime(TimeDelta::Millis(1000));
  EXPECT_DOUBLE_EQ(1.0, tracker.ComputeRate());

  clock.AdvanceTime(TimeDelta::Millis(2000));
  EXPECT_DOUBLE_EQ(0.0, tracker.ComputeRate());

  clock.AdvanceTime(TimeDelta::Millis(2000));
  tracker.AddSamples(1);
  EXPECT_DOUBLE_EQ(1.0, tracker.ComputeRate());
}

TEST(RateTrackerTest, TestRolloff) {
  webrtc::SimulatedClock clock(0);
  RateTracker tracker(&clock, kBucketInterval, kBucketCount);
  for (int i = 0; i < 10; ++i) {
    tracker.AddSamples(1U);
    clock.AdvanceTime(TimeDelta::Millis(100));
  }
  EXPECT_DOUBLE_EQ(10.0, tracker.ComputeRate());

  for (int i = 0; i < 10; ++i) {
    tracker.AddSamples(1U);
    clock.AdvanceTime(TimeDelta::Millis(50));
  }
  EXPECT_DOUBLE_EQ(15.0, tracker.ComputeRate());
  EXPECT_DOUBLE_EQ(20.0, tracker.ComputeRateForInterval(500));

  for (int i = 0; i < 10; ++i) {
    tracker.AddSamples(1U);
    clock.AdvanceTime(TimeDelta::Millis(50));
  }
  EXPECT_DOUBLE_EQ(20.0, tracker.ComputeRate());
}

TEST(RateTrackerTest, TestGetUnitSecondsAfterInitialValue) {
  webrtc::SimulatedClock clock(0);
  RateTracker tracker(&clock, kBucketInterval, kBucketCount);
  tracker.AddSamples(1234);
  clock.AdvanceTime(TimeDelta::Millis(1000));
  EXPECT_DOUBLE_EQ(1234.0, tracker.ComputeRateForInterval(1000));
}

TEST(RateTrackerTest, TestLargeNumbers) {
  webrtc::SimulatedClock clock(0);
  RateTracker tracker(&clock, kBucketInterval, kBucketCount);
  const uint64_t large_number = 0x100000000;
  tracker.AddSamples(large_number);
  clock.AdvanceTime(TimeDelta::Millis(1000));
  tracker.AddSamples(large_number);
  EXPECT_DOUBLE_EQ(large_number * 2, tracker.ComputeRate());
}

}  // namespace
}  // namespace webrtc
