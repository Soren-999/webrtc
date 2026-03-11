/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "pc/loss_based_circuit_breaker.h"

#include <cstddef>

#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/data_size.h"
#include "api/units/timestamp.h"
#include "modules/congestion_controller/goog_cc/acknowledged_bitrate_estimator_interface.h"
#include "rtc_base/logging.h"

namespace webrtc {

LossBasedCircuitBreaker::LossBasedCircuitBreaker(
    const FieldTrialsView* field_trials,
    Config config)
    : config_(config),
      loss_based_estimator_(field_trials),
      acked_bitrate_estimator_(
          AcknowledgedBitrateEstimatorInterface::Create(field_trials)) {}

bool LossBasedCircuitBreaker::AllowSend(size_t packet_size_bytes,
                                        Timestamp now) {
  // Always record the attempted send for rate tracking, regardless of whether
  // the packet will be dropped.
  send_history_.push_back({packet_size_bytes, now});
  PruneSendHistory(now);

  if (!loss_based_estimator_.IsReady()) {
    return true;
  }

  DataRate send_rate = ComputeSendRate(now);
  DataRate estimate =
      loss_based_estimator_.GetLossBasedResult().bandwidth_estimate;

  if (send_rate.IsZero() || estimate.IsZero() || estimate.IsPlusInfinity()) {
    return !tripped_;
  }

  if (!tripped_) {
    // Trip when: estimate < send_rate * (1 - trip_margin).
    if (estimate < send_rate * (1.0 - config_.trip_margin)) {
      // TODO(kagh): should it send n warnings to the app before tripping the circuit breaker?
      tripped_ = true;
      recovery_start_time_ = Timestamp::MinusInfinity();
      RTC_LOG(LS_INFO) << "Circuit breaker tripped: estimate=" << estimate.bps()
                       << "bps, send_rate=" << send_rate.bps() << "bps";
      // TODO(kagh): let the app know about it 
    }
  } else {
    // Recover when: send_rate <= estimate * (1 + recovery_margin) for
    // at least recovery_duration.
    if (send_rate <= estimate * (1.0 + config_.recovery_margin)) {
      if (recovery_start_time_.IsMinusInfinity()) {
        recovery_start_time_ = now;
      } else if (now - recovery_start_time_ >= config_.recovery_duration) {
        tripped_ = false;
        recovery_start_time_ = Timestamp::MinusInfinity();
        RTC_LOG(LS_INFO) << "Circuit breaker recovered: estimate="
                         << estimate.bps()
                         << "bps, send_rate=" << send_rate.bps() << "bps";
        // TODO(kagh): let the app know about it
      }
    } else {
      // Reset recovery timer; the app is still sending too fast.
      recovery_start_time_ = Timestamp::MinusInfinity();
    }
  }

  return !tripped_;
}

void LossBasedCircuitBreaker::OnTransportFeedback(
    const TransportPacketsFeedback& feedback) {
  acked_bitrate_estimator_->IncomingPacketFeedbackVector(
      feedback.SortedByReceiveTime());
  std::optional<DataRate> acked_bitrate = acked_bitrate_estimator_->bitrate();
  if (acked_bitrate.has_value()) {
    loss_based_estimator_.SetAcknowledgedBitrate(*acked_bitrate);
  }

  // TODO(kagh): LossBasedBweV2 requires a delay_based_estimate.
  // Temporarily using the configured initial_estimate.
  // TODO(kagh): Do we need to detect ALR for circuit breaker?
  DataRate delay_based_estimate = config_.initial_estimate;
  loss_based_estimator_.UpdateBandwidthEstimate(feedback.packet_feedbacks,
                                                delay_based_estimate,
                                                /*in_alr=*/false);
}

bool LossBasedCircuitBreaker::IsTripped() const {
  return tripped_;
}

DataRate LossBasedCircuitBreaker::ComputeSendRate(Timestamp now) const {
  if (send_history_.empty()) {
    return DataRate::Zero();
  }

  Timestamp window_start = now - config_.send_rate_window;
  size_t total_bytes = 0;
  for (const auto& record : send_history_) {
    if (record.time >= window_start) {
      total_bytes += record.bytes;
    }
  }

  if (config_.send_rate_window.IsZero()) {
    return DataRate::Zero();
  }

  return DataSize::Bytes(total_bytes) / config_.send_rate_window;
}

void LossBasedCircuitBreaker::PruneSendHistory(Timestamp now) {
  Timestamp window_start = now - config_.send_rate_window;
  while (!send_history_.empty() && send_history_.front().time < window_start) {
    send_history_.pop_front();
  }
}

}  // namespace webrtc
