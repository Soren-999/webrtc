/*
 *  Copyright 2025 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/congestion_controller/scream/queue_delay_controller.h"

#include <algorithm>

#include "api/transport/network_types.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "rtc_base/logging.h"

namespace webrtc {

QueueDelayController::QueueDelayController(Config config)
    : config_(config), base_delay_history_(config_.base_delay_window_length) {}

void QueueDelayController::OnTransportPacketsFeedback(
    const TransportPacketsFeedback& msg) {
  if (last_base_delay_update_.IsInfinite()) {
    last_base_delay_update_ = msg.feedback_time;
    base_delay_history_.Insert(TimeDelta::PlusInfinity());
  }
  last_smoothed_rtt_ = msg.smoothed_rtt;
  bool time_to_update_qdelay_avg =
      (msg.feedback_time - last_update_qdelay_avg_time_) >=
      std::min(config_.virtual_rtt, msg.smoothed_rtt);

  TimeDelta owd = TimeDelta::PlusInfinity();
  for (const auto& packet : msg.ReceivedWithSendInfo()) {
    owd = packet.receive_time - packet.sent_packet.send_time;
    if (next_base_delay_ > owd) {
      next_base_delay_ = owd;
    }
  }
  if (time_to_update_qdelay_avg) {
    last_update_qdelay_avg_time_ = msg.feedback_time;
    TimeDelta current_qdelay =
        owd - std::min(next_base_delay_, base_delay_history_.GetMin());
    // `queue_delay_avg_` is updated with a slow attack,fast decay EWMA filter.
    // Only the last packet's delay is used from each feedback.
    if (time_to_update_qdelay_avg) {
      if (current_qdelay < queue_delay_avg_) {
        queue_delay_avg_ = current_qdelay;
      } else {
        queue_delay_avg_ = config_.q_delay_avg_g * current_qdelay +
                           (1.0 - config_.q_delay_avg_g) * queue_delay_avg_;
      }
    }
  }
  RTC_LOG_IF(LS_VERBOSE, time_to_update_qdelay_avg)
      << "Updated queue delay:" << queue_delay_avg_
      << " smoothed rtt=" << msg.smoothed_rtt;

  if (msg.feedback_time - last_base_delay_update_ >=
      config_.base_delay_history_update_interval) {
    base_delay_history_.Insert(next_base_delay_);
    last_base_delay_update_ = msg.feedback_time;
    next_base_delay_ = TimeDelta::PlusInfinity();
  }
}

bool QueueDelayController::HasQueueDelayIncreased() const {
  return queue_delay_avg_ >
         config_.queue_delay_target * config_.queue_delay_increased_threshold;
}

bool QueueDelayController::ShouldReduceReferenceWindow() const {
  return (queue_delay_avg_ >
          config_.queue_delay_target *
              config_.should_reduce_reference_window_threshold);
}

DataSize QueueDelayController::UpdateReferenceWindow(
    DataSize rew_window) const {
  // `min_delay_based_bwe_`put a lower bound on the reference window.
  DataSize min_allowed_reference_window =
      min_delay_based_bwe_ * last_smoothed_rtt_;

  if (rew_window < min_allowed_reference_window) {
    return min_allowed_reference_window;
  }
  double l4s_alpha_v =
      std::clamp((queue_delay_avg_ -
                  config_.queue_delay_target *
                      config_.should_reduce_reference_window_threshold) /
                     (config_.queue_delay_target *
                      config_.should_reduce_reference_window_threshold),
                 0.0, 1.0);
  RTC_LOG(LS_INFO) << "delay backoff"
                   << (1 -
                       l4s_alpha_v *
                           config_.should_reduce_reference_window_threshold);
  return std::max(
      min_allowed_reference_window,
      (1 - l4s_alpha_v * config_.should_reduce_reference_window_threshold) *
          rew_window);
}

}  // namespace webrtc
