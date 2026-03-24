/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef PC_LOSS_BASED_CIRCUIT_BREAKER_H_
#define PC_LOSS_BASED_CIRCUIT_BREAKER_H_

#include <memory>

#include "api/array_view.h"
#include "api/field_trials_view.h"
#include "api/task_queue/task_queue_base.h"
#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "modules/congestion_controller/goog_cc/acknowledged_bitrate_estimator_interface.h"
#include "modules/congestion_controller/goog_cc/loss_based_bwe_v2.h"
#include "pc/circuit_breaker.h"
#include "rtc_base/bitrate_tracker.h"
#include "rtc_base/task_utils/repeating_task.h"
#include "system_wrappers/include/clock.h"

namespace webrtc {

class LossBasedCircuitBreaker : public CircuitBreaker {
 public:
  LossBasedCircuitBreaker(const FieldTrialsView* field_trials,
                          CircuitBreaker::Observer* observer,
                          TaskQueueBase* task_queue,
                          Clock* clock);
  ~LossBasedCircuitBreaker() override;

  State GetState() const override { return state_; }
  bool ShouldDropPacket(DataSize packet_size, Timestamp now) override;
  void OnFeedback(ArrayView<const PacketResult> results,
                  Timestamp now) override;

 private:
  void EvaluateWarning(DataRate send_bitrate, DataRate bwe, Timestamp now);
  void EvaluateTrip(DataRate send_bitrate, DataRate bwe, Timestamp now);
  void TransitionTo(State new_state, Timestamp now);

  static constexpr double kWarnFactor = 1;
  static constexpr double kTripFactor = 1.1;
  static constexpr double kReTripFactor = 1;

  static constexpr DataRate kDelayBasedEstimate =
      DataRate::KilobitsPerSec(20000);

  static constexpr TimeDelta kWarnDuration = TimeDelta::Seconds(2);
  static constexpr TimeDelta kTripDuration = TimeDelta::Seconds(3);
  static constexpr TimeDelta kOpenTimeoutBase = TimeDelta::Seconds(5);
  static constexpr TimeDelta kOpenTimeoutMax = TimeDelta::Seconds(60);
  static constexpr TimeDelta kHalfOpenDuration = TimeDelta::Seconds(3);
  static constexpr int kBackoffMultiplier = 2;

  TaskQueueBase* const task_queue_;
  Clock* const clock_;
  LossBasedBweV2 bwe_;
  bool bwe_enabled_;
  std::unique_ptr<AcknowledgedBitrateEstimatorInterface>
      acked_bitrate_estimator_;
  BitrateTracker send_bitrate_tracker_;
  CircuitBreaker::Observer* observer_;
  State state_ = State::kClosed;

  Timestamp warn_condition_start_ = Timestamp::MinusInfinity();
  Timestamp trip_condition_start_ = Timestamp::MinusInfinity();

  TimeDelta open_timeout_ = kOpenTimeoutBase;
  RepeatingTaskHandle open_timer_;

  bool feedback_received_in_half_open_ = false;
  bool packets_sent_in_half_open_ = false;
  RepeatingTaskHandle half_open_timer_;
};

}  // namespace webrtc
#endif  // PC_LOSS_BASED_CIRCUIT_BREAKER_H_
