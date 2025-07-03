/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/congestion_controller/goog_cc/rtt_based_backoff.h"

#include <algorithm>

#include "api/field_trials.h"
#include "api/units/data_rate.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "test/create_test_field_trials.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

TEST(RttBasedBackoff, RttIsAboveLimitIfRttGreaterThanLimit) {
  FieldTrials key_value_config = CreateTestFieldTrials();
  RttBasedBackoff rtt_based_backoff(key_value_config);
  rtt_based_backoff.UpdatePropagationRtt(
      /*at_time=*/Timestamp::Millis(123),
      /*propagation_rtt=*/TimeDelta::Millis(5000));
  EXPECT_TRUE(rtt_based_backoff.IsRttAboveLimit());
}

TEST(RttBasedBackoff, RttIsBelowLimitIfRttLessThanLimit) {
  FieldTrials key_value_config = CreateTestFieldTrials();
  RttBasedBackoff rtt_based_backoff(key_value_config);

  rtt_based_backoff.UpdatePropagationRtt(
      /*at_time=*/Timestamp::Millis(123),
      /*propagation_rtt=*/TimeDelta::Millis(1000));
  EXPECT_FALSE(rtt_based_backoff.IsRttAboveLimit());
}

TEST(RttBasedBackoff, GetBackOffRateInfiniteWhenRttLow) {
  FieldTrials key_value_config = CreateTestFieldTrials();
  RttBasedBackoff rtt_based_backoff(key_value_config);

  Timestamp now = Timestamp::Seconds(123);
  rtt_based_backoff.OnSentPacket({.send_time = now});
  rtt_based_backoff.OnTargetRateChanged(DataRate::KilobitsPerSec(500));
  rtt_based_backoff.UpdatePropagationRtt(
      now,
      /*propagation_rtt=*/TimeDelta::Millis(1000));
  EXPECT_FALSE(rtt_based_backoff.OnPeriodicUpdate(now));
  EXPECT_EQ(rtt_based_backoff.GetBackOffRate(), DataRate::PlusInfinity());
}

TEST(RttBasedBackoff,
     GetBackOffRateDecreaseWhenRttHighAndInfiniteWhenDecreaseBelowThreshold) {
  FieldTrials key_value_config = CreateTestFieldTrials();
  RttBasedBackoff rtt_based_backoff(key_value_config);
  Timestamp now = Timestamp::Seconds(123);

  rtt_based_backoff.OnSentPacket({.send_time = now});
  rtt_based_backoff.OnTargetRateChanged(DataRate::KilobitsPerSec(500));
  rtt_based_backoff.UpdatePropagationRtt(
      now,
      /*propagation_rtt=*/TimeDelta::Millis(4000));
  EXPECT_TRUE(rtt_based_backoff.OnPeriodicUpdate(now));
  EXPECT_LT(rtt_based_backoff.GetBackOffRate(), DataRate::KilobitsPerSec(500));

  rtt_based_backoff.UpdatePropagationRtt(
      now,
      /*propagation_rtt=*/TimeDelta::Millis(1000));
  EXPECT_TRUE(rtt_based_backoff.OnPeriodicUpdate(now));
  EXPECT_EQ(rtt_based_backoff.GetBackOffRate(), DataRate::PlusInfinity());
}

TEST(RttBasedBackoff, GetBackOffRateDecreaseWhenPacketsSentAndNoRttUpdate) {
  FieldTrials key_value_config = CreateTestFieldTrials();
  RttBasedBackoff rtt_based_backoff(key_value_config);
  Timestamp now = Timestamp::Seconds(123);

  rtt_based_backoff.OnSentPacket({.send_time = now});
  rtt_based_backoff.OnTargetRateChanged(DataRate::KilobitsPerSec(500));
  rtt_based_backoff.UpdatePropagationRtt(
      now,
      /*propagation_rtt=*/TimeDelta::Millis(2000));
  ASSERT_FALSE(rtt_based_backoff.OnPeriodicUpdate(now));
  ASSERT_EQ(rtt_based_backoff.GetBackOffRate(), DataRate::PlusInfinity());

  // Packets are sent, but no feedback for 2 seconds.
  Timestamp end_time = now + TimeDelta::Seconds(2);
  while (now < end_time) {
    now += TimeDelta::Millis(200);
    rtt_based_backoff.OnSentPacket({.send_time = now});
    if (rtt_based_backoff.OnPeriodicUpdate(now)) {
      rtt_based_backoff.OnTargetRateChanged(std::min(
          rtt_based_backoff.GetBackOffRate(), DataRate::KilobitsPerSec(500)));
    }
  }
  EXPECT_LT(rtt_based_backoff.GetBackOffRate(), DataRate::KilobitsPerSec(500));
}

}  // namespace
}  // namespace webrtc
