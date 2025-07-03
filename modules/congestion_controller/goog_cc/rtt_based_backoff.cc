/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 *
 */

#include "modules/congestion_controller/goog_cc/rtt_based_backoff.h"

#include <algorithm>

#include "api/field_trials_view.h"
#include "api/units/data_rate.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/experiments/field_trial_parser.h"

namespace webrtc {

RttBasedBackoff::RttBasedBackoff(const FieldTrialsView& key_value_config)
    : disabled_("Disabled"),
      configured_limit_("limit", TimeDelta::Seconds(3)),
      drop_fraction_("fraction", 0.8),
      drop_interval_("interval", TimeDelta::Seconds(1)),
      bandwidth_floor_("floor", DataRate::KilobitsPerSec(5)),
      rtt_limit_(TimeDelta::PlusInfinity()),
      time_last_decrease_due_to_rtt_(Timestamp::MinusInfinity()),
      // By initializing this to plus infinity, we make sure that we never
      // trigger rtt backoff unless packet feedback is enabled.
      last_propagation_rtt_update_(Timestamp::PlusInfinity()),
      last_propagation_rtt_(TimeDelta::Zero()),
      last_packet_sent_(Timestamp::MinusInfinity()) {
  ParseFieldTrial({&disabled_, &configured_limit_, &drop_fraction_,
                   &drop_interval_, &bandwidth_floor_},
                  key_value_config.Lookup("WebRTC-Bwe-MaxRttLimit"));
  if (!disabled_) {
    rtt_limit_ = configured_limit_.Get();
  }
}

RttBasedBackoff::~RttBasedBackoff() = default;

void RttBasedBackoff::UpdatePropagationRtt(Timestamp at_time,
                                           TimeDelta propagation_rtt) {
  last_propagation_rtt_update_ = at_time;
  last_propagation_rtt_ = propagation_rtt;
}

bool RttBasedBackoff::IsRttAboveLimit() const {
  return CorrectedRtt() > rtt_limit_;
}

TimeDelta RttBasedBackoff::CorrectedRtt() const {
  // Avoid timeout when no packets are being sent.
  TimeDelta timeout_correction = std::max(
      last_packet_sent_ - last_propagation_rtt_update_, TimeDelta::Zero());
  return timeout_correction + last_propagation_rtt_;
}

void RttBasedBackoff::OnRouteChange() {
  back_off_rate_ = DataRate::PlusInfinity();
  time_last_decrease_due_to_rtt_ = Timestamp::MinusInfinity();
}

bool RttBasedBackoff::OnPeriodicUpdate(Timestamp at_time) {
  if (IsRttAboveLimit()) {
    if (at_time - time_last_decrease_due_to_rtt_ >= drop_interval_ &&
        current_target_ > bandwidth_floor_) {
      time_last_decrease_due_to_rtt_ = at_time;
      back_off_rate_ =
          std::max(current_target_ * drop_fraction_, bandwidth_floor_.Get());
      return true;
    }
  } else if (back_off_rate_.IsFinite()) {
    back_off_rate_ = DataRate::PlusInfinity();
    return true;
  }
  return false;
}

}  // namespace webrtc
