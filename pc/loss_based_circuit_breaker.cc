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

#include <algorithm>
#include <vector>

#include "api/task_queue/task_queue_base.h"
#include "api/units/data_rate.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "modules/congestion_controller/goog_cc/acknowledged_bitrate_estimator_interface.h"
#include "rtc_base/logging.h"
#include "rtc_base/task_utils/repeating_task.h"
#include "system_wrappers/include/clock.h"

namespace webrtc {

LossBasedCircuitBreaker::LossBasedCircuitBreaker(
    const FieldTrialsView* field_trials,
    CircuitBreaker::Observer* observer,
    TaskQueueBase* task_queue,
    Clock* clock)
    : task_queue_(task_queue),
      clock_(clock),
      bwe_(field_trials),
      bwe_enabled_(bwe_.IsEnabled()),
      acked_bitrate_estimator_(
          AcknowledgedBitrateEstimatorInterface::Create(field_trials)),
      send_bitrate_tracker_(TimeDelta::Seconds(1)),
      observer_(observer) {
  RTC_CHECK(observer_);
  RTC_CHECK(task_queue_);
  RTC_CHECK(clock_);
  if (!bwe_enabled_) {
    RTC_LOG(LS_WARNING)
        << "LossBasedBweV2 not enabled; circuit breaker inactive.";
  }
}

LossBasedCircuitBreaker::~LossBasedCircuitBreaker() {
  open_timer_.Stop();
  half_open_timer_.Stop();
}

bool LossBasedCircuitBreaker::ShouldDropPacket(DataSize packet_size,
                                               Timestamp now) {
  // Always track the app's intended send rate, even for dropped packets.
  send_bitrate_tracker_.Update(packet_size, now);

  RTC_LOG(LS_VERBOSE) << "CircuitBreaker::ShouldDropPacket state="
                      << static_cast<int>(state_);
  switch (state_) {
    case State::kOpen:
      return true;
    case State::kHalfOpen:
      packets_sent_in_half_open_ = true;
      return false;
    case State::kClosed:
      return false;
  }
}

void LossBasedCircuitBreaker::OnFeedback(ArrayView<const PacketResult> results,
                                         Timestamp now) {
  if (!bwe_enabled_) {
    return;
  }

  std::vector<PacketResult> received_packets;
  received_packets.reserve(results.size());
  for (const auto& result : results) {
    if (result.IsReceived()) {
      received_packets.push_back(result);
    }
  }
  if (!received_packets.empty()) {
    std::sort(received_packets.begin(), received_packets.end(),
              PacketResult::ReceiveTimeOrder());
    acked_bitrate_estimator_->IncomingPacketFeedbackVector(received_packets);
  }
  std::optional<DataRate> acked_bitrate = acked_bitrate_estimator_->bitrate();
  if (acked_bitrate.has_value()) {
    bwe_.SetAcknowledgedBitrate(*acked_bitrate);
  }

  // TODO(kagh): delay_based_estimate is hardcoded. Need to fix it?
  bwe_.UpdateBandwidthEstimate(results,
                               /*delay_based_estimate=*/kDelayBasedEstimate,
                               /*in_alr=*/false);

  LossBasedBweV2::Result bwe_result = bwe_.GetLossBasedResult();
  DataRate bwe_estimate = bwe_result.bandwidth_estimate;
  if (bwe_estimate.IsInfinite() || !bwe_.IsReady()) {
    RTC_LOG(LS_WARNING) << "OnFeedback bwe_estimate is infinite:"
                        << bwe_estimate.IsInfinite()
                        << " bwe_estimate is_ready: " << bwe_.IsReady();
    return;
  }

  DataRate send_bitrate =
      send_bitrate_tracker_.Rate(now).value_or(DataRate::Zero());

  RTC_LOG(LS_INFO) << "CircuitBreaker::OnFeedback state="
                   << static_cast<int>(state_)
                   << " send_bitrate=" << send_bitrate.bps()
                   << " bwe_estimate=" << bwe_estimate.bps() << " ratio="
                   << (send_bitrate.bps<double>() / bwe_estimate.bps<double>());

  switch (state_) {
    case State::kClosed:
      EvaluateWarning(send_bitrate, bwe_estimate, now);
      EvaluateTrip(send_bitrate, bwe_estimate, now);
      break;
    case State::kOpen:
      // Timer-driven only. Nothing to do.
      break;
    case State::kHalfOpen:
      feedback_received_in_half_open_ = true;
      if (send_bitrate > bwe_estimate * kReTripFactor) {
        RTC_LOG(LS_WARNING)
            << "CircuitBreaker: HalfOpen re-trip, ratio="
            << (send_bitrate.bps<double>() / bwe_estimate.bps<double>());
        half_open_timer_.Stop();
        TransitionTo(State::kOpen, now);
      }
      break;
  }
}

void LossBasedCircuitBreaker::EvaluateWarning(DataRate send_bitrate,
                                              DataRate bwe,
                                              Timestamp now) {
  if (send_bitrate > bwe * kWarnFactor) {
    if (warn_condition_start_.IsMinusInfinity()) {
      RTC_LOG(LS_INFO) << "CircuitBreaker: warn condition started";
      warn_condition_start_ = now;
    } else if (now - warn_condition_start_ >= kWarnDuration) {
      RTC_LOG(LS_WARNING) << "CircuitBreaker: firing overuse warning";
      observer_->OnCircuitBreakerOveruseWarning();
      warn_condition_start_ = now;  // Reset; re-fires if condition persists.
    }
  } else {
    if (!warn_condition_start_.IsMinusInfinity()) {
      RTC_LOG(LS_INFO) << "CircuitBreaker: warn condition cleared";
    }
    warn_condition_start_ = Timestamp::MinusInfinity();
  }
}

void LossBasedCircuitBreaker::EvaluateTrip(DataRate send_bitrate,
                                           DataRate bwe,
                                           Timestamp now) {
  if (send_bitrate > bwe * kTripFactor) {
    if (trip_condition_start_.IsMinusInfinity()) {
      RTC_LOG(LS_INFO) << "CircuitBreaker: trip condition started";
      trip_condition_start_ = now;
    } else if (now - trip_condition_start_ >= kTripDuration) {
      RTC_LOG(LS_WARNING) << "CircuitBreaker: trip duration met, opening";
      TransitionTo(State::kOpen, now);
    }
  } else {
    if (!trip_condition_start_.IsMinusInfinity()) {
      RTC_LOG(LS_INFO) << "CircuitBreaker: trip condition cleared";
    }
    trip_condition_start_ = Timestamp::MinusInfinity();
  }
}

void LossBasedCircuitBreaker::TransitionTo(State new_state, Timestamp now) {
  if (new_state == state_) {
    return;
  }
  RTC_LOG(LS_WARNING) << "CircuitBreaker: transition "
                      << static_cast<int>(state_) << " -> "
                      << static_cast<int>(new_state)
                      << " open_timeout=" << open_timeout_.ms() << "ms";
  State old_state = state_;
  state_ = new_state;

  open_timer_.Stop();
  half_open_timer_.Stop();

  switch (new_state) {
    case State::kOpen:
      if (old_state == State::kHalfOpen) {
        open_timeout_ =
            std::min(open_timeout_ * kBackoffMultiplier, kOpenTimeoutMax);
      }
      open_timer_ =
          RepeatingTaskHandle::DelayedStart(task_queue_, open_timeout_, [this] {
            TransitionTo(State::kHalfOpen, clock_->CurrentTime());
            return TimeDelta::PlusInfinity();
          });
      trip_condition_start_ = Timestamp::MinusInfinity();
      warn_condition_start_ = Timestamp::MinusInfinity();
      break;

    case State::kHalfOpen:
      feedback_received_in_half_open_ = false;
      packets_sent_in_half_open_ = false;
      half_open_timer_ = RepeatingTaskHandle::DelayedStart(
          task_queue_, kHalfOpenDuration, [this] {
            if (feedback_received_in_half_open_) {
              TransitionTo(State::kClosed, clock_->CurrentTime());
            } else if (packets_sent_in_half_open_) {
              TransitionTo(State::kOpen, clock_->CurrentTime());
            } else {
              TransitionTo(State::kClosed, clock_->CurrentTime());
            }
            return TimeDelta::PlusInfinity();
          });
      break;

    case State::kClosed:
      open_timeout_ = kOpenTimeoutBase;
      trip_condition_start_ = Timestamp::MinusInfinity();
      warn_condition_start_ = Timestamp::MinusInfinity();
      break;
  }
  observer_->OnCircuitBreakerStateChanged(new_state);
}

}  // namespace webrtc
