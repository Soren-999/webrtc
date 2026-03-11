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

#include <cstddef>
#include <deque>
#include <memory>

#include "api/field_trials_view.h"
#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "modules/congestion_controller/goog_cc/acknowledged_bitrate_estimator_interface.h"
#include "modules/congestion_controller/goog_cc/loss_based_bwe_v2.h"
#include "pc/datagram_circuit_breaker.h"

namespace webrtc {

// Circuit breaker implementation using loss-based bandwidth estimation (v2)
// from the Google Congestion Control (GCC) algorithm.
//
// The circuit breaker trips when the loss-based bandwidth estimate falls
// below the app's attempted send rate by more than `trip_margin`. It recovers
// when the app's attempted send rate stays within `recovery_margin` of the
// estimate for at least `recovery_duration`.
class LossBasedCircuitBreaker : public DatagramCircuitBreaker {
 public:
  struct Config {
    // Trip when: estimate < send_rate * (1 - trip_margin).
    double trip_margin = 0.10;
    // Recover when: send_rate <= estimate * (1 + recovery_margin).
    double recovery_margin = 0.10;
    // Duration the send rate must stay within bounds for recovery.
    TimeDelta recovery_duration = TimeDelta::Seconds(2);
    // Window over which to compute the app's attempted send rate.
    TimeDelta send_rate_window = TimeDelta::Seconds(1);
    // Initial bandwidth estimate fed to the loss-based estimator.
    DataRate initial_estimate = DataRate::KilobitsPerSec(3000);
  };

  LossBasedCircuitBreaker(const FieldTrialsView* field_trials, Config config);
  ~LossBasedCircuitBreaker() override = default;

  // DatagramCircuitBreaker implementation.
  bool AllowSend(size_t packet_size_bytes, Timestamp now) override;
  void OnTransportFeedback(const TransportPacketsFeedback& feedback) override;
  bool IsTripped() const override;

 private:
  DataRate ComputeSendRate(Timestamp now) const;
  void PruneSendHistory(Timestamp now);

  const Config config_;
  LossBasedBweV2 loss_based_estimator_;
  std::unique_ptr<AcknowledgedBitrateEstimatorInterface>
      acked_bitrate_estimator_;

  struct SendRecord {
    size_t bytes;
    Timestamp time;
  };
  std::deque<SendRecord> send_history_;

  bool tripped_ = false;
  // Time when the recovery condition was first continuously met.
  Timestamp recovery_start_time_ = Timestamp::MinusInfinity();
};

}  // namespace webrtc

#endif  // PC_LOSS_BASED_CIRCUIT_BREAKER_H_
