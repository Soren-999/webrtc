/*
 *  Copyright 2025 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef MODULES_CONGESTION_CONTROLLER_SCREAM_QUEUE_DELAY_CONTROLLER_H_
#define MODULES_CONGESTION_CONTROLLER_SCREAM_QUEUE_DELAY_CONTROLLER_H_

#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/numerics/windowed_min_filter.h"

namespace webrtc {
// Implements logic necessary for backing off if queue delay increase as
// proposed in
// https://datatracker.ietf.org/doc/draft-johansson-ccwg-rfc8298bis-screamv2/.
// The functionality is split out into a separate class since it may be possible
// to replace this logic with the trend line filter from Goog CC or a ML model.
class QueueDelayController {
 public:
  struct Config {
    // Exponentially Weighted Moving Average (EWMA)factor for 'queue_delay_avg_'
    // 'queue_delay_avg_' is updated using the last packet in every feedback.
    double q_delay_avg_g = 1.0 / 4.0;

    TimeDelta virtual_rtt;

    // Determines the length of the base delay history.
    int base_delay_window_length = 10;
    // Determines how often the base delay history is updated.
    TimeDelta base_delay_history_update_interval = TimeDelta::Minutes(1);

    // Initial queue delay target.
    // TODO: bugs.webrtc.org/447037083 -  Consider implementing 4.2.1.4.1.
    // Competing Flows Compensation.
    TimeDelta queue_delay_target = TimeDelta::Millis(100);

    // HasQueueDelayIncreased will return true if queue delay is higher
    // than `qdelay_target`* `queue_delay_increased_threshold`.
    double queue_delay_increased_threshold = 0.25;

    // ShouldReduceReferenceWindow will return true if queue delay is
    // higher than `qdelay_target`* `should_reduce_reference_window_threshold`.
    double should_reduce_reference_window_threshold = 0.10;
  };

  explicit QueueDelayController(Config config);

  void OnTransportPacketsFeedback(const TransportPacketsFeedback& msg);

  // Set a limit on how much the the reference window can be reduced due to
  // increased delay.
  void SetMinDelayBasedBwe(DataRate min_delay_based_bwe) {
    min_delay_based_bwe_ = min_delay_based_bwe;
  }
  // Should reference window be reduced due to delay.
  // From 4.2.2.1. (queue_qdelay >= queue_delay_target*0.5)
  bool ShouldReduceReferenceWindow() const;

  // From 4.2.2.1. (queue_qdelay >= queue_delay_target * 0.25)
  bool HasQueueDelayIncreased() const;

  DataSize UpdateReferenceWindow(DataSize rew_window) const;

  // Public for testing and logging.
  TimeDelta queue_delay() const { return queue_delay_avg_; }

 private:
  Config config_;
  DataRate min_delay_based_bwe_;

  // For computing min one way delay and compensate for clock drift.
  // Based https://datatracker.ietf.org/doc/html/rfc6817
  Timestamp last_base_delay_update_ = Timestamp::MinusInfinity();
  TimeDelta next_base_delay_ = TimeDelta::PlusInfinity();
  WindowedMinFilter<TimeDelta> base_delay_history_;

  TimeDelta last_smoothed_rtt_ = TimeDelta::Zero();
  Timestamp last_update_qdelay_avg_time_ = Timestamp::MinusInfinity();
  TimeDelta queue_delay_avg_ = TimeDelta::PlusInfinity();
};

}  // namespace webrtc
#endif  // MODULES_CONGESTION_CONTROLLER_SCREAM_QUEUE_DELAY_CONTROLLER_H_
