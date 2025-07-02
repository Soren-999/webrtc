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
#ifndef MODULES_CONGESTION_CONTROLLER_GOOG_CC_RTT_BASED_BACKOFF_H_
#define MODULES_CONGESTION_CONTROLLER_GOOG_CC_RTT_BASED_BACKOFF_H_

#include "api/field_trials_view.h"
#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/experiments/field_trial_parser.h"

namespace webrtc {

class RttBasedBackoff {
 public:
  explicit RttBasedBackoff(const FieldTrialsView& key_value_config);
  ~RttBasedBackoff();
  void UpdatePropagationRtt(Timestamp at_time, TimeDelta propagation_rtt);
  void OnRouteChange();
  DataRate GetBackOffRate() const { return back_off_rate_; }
  bool IsRttAboveLimit() const;
  bool OnPeriodicUpdate(Timestamp at_time);
  void OnSentPacket(const SentPacket& sent_packet) {
    last_packet_sent_ = sent_packet.send_time;
  }
  void OnTargetRateChanged(DataRate target_rate) {
    current_target_ = target_rate;
  }

 private:
  TimeDelta CorrectedRtt() const;

  FieldTrialFlag disabled_;
  FieldTrialParameter<TimeDelta> configured_limit_;
  FieldTrialParameter<double> drop_fraction_;
  FieldTrialParameter<TimeDelta> drop_interval_;
  FieldTrialParameter<DataRate> bandwidth_floor_;

  DataRate back_off_rate_ = DataRate::PlusInfinity();
  DataRate current_target_;
  TimeDelta rtt_limit_;
  Timestamp time_last_decrease_due_to_rtt_;
  Timestamp last_propagation_rtt_update_;
  TimeDelta last_propagation_rtt_;
  Timestamp last_packet_sent_;
};

}  // namespace webrtc

#endif  // MODULES_CONGESTION_CONTROLLER_GOOG_CC_RTT_BASED_BACKOFF_H_
