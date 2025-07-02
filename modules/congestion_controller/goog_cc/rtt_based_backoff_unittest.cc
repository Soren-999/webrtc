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

}  // namespace
}  // namespace webrtc
