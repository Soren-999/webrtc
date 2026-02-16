/*
 *  Copyright 2025 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/congestion_controller/scream/delay_based_congestion_control.h"

#include <algorithm>
#include <vector>

#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "modules/congestion_controller/scream/scream_v2_parameters.h"
#include "rtc_base/checks.h"

namespace webrtc {

DelayBasedCongestionControl::DelayBasedCongestionControl(
    ScreamV2Parameters params)
    : params_(params),
      base_delay_history_(params_.base_delay_window_length.Get()) {
  ResetQueueDelay();
}

void DelayBasedCongestionControl::OnTransportPacketsFeedback(
    const TransportPacketsFeedback& msg,
    TimeDelta pacing_window) {
  if (msg.PacketsWithFeedback().empty()) {
    return;
  }
  std::vector<PacketResult> received_packets = msg.ReceivedWithSendInfo();
  if (received_packets.empty()) {
    return;
  }
  TimeDelta min_one_way_delay = TimeDelta::PlusInfinity();
  TimeDelta max_one_way_delay = TimeDelta::MinusInfinity();

  TimeDelta rtt_sample = TimeDelta::PlusInfinity();
  for (const PacketResult& packet : received_packets) {
    TimeDelta one_way_delay =
        packet.receive_time - packet.sent_packet.send_time;
    next_base_delay_ = std::min(next_base_delay_, one_way_delay);
    min_one_way_delay = std::min(min_one_way_delay, one_way_delay);
    max_one_way_delay = std::max(max_one_way_delay, one_way_delay);
    rtt_sample = std::min(
        rtt_sample,
        std::max(msg.feedback_time - packet.sent_packet.send_time -
                     received_packets.back().arrival_time_offset.value_or(
                         TimeDelta::Zero()),
                 TimeDelta::Zero()));
  }
  UpdateSmoothedRtt(std::min(rtt_sample, last_min_rtt_sample_));
  last_min_rtt_sample_ = rtt_sample;

  TimeDelta min_queue_delay = min_one_way_delay - min_base_delay();
  if (min_queue_delay > params_.queue_delay_drain_threshold.Get()) {
    if (min_queue_delay_above_threshold_start_.IsInfinite()) {
      min_queue_delay_above_threshold_start_ = msg.feedback_time;
    }
  } else {
    min_queue_delay_above_threshold_start_ = Timestamp::MinusInfinity();
  }
  UpdateQueueDelayDevNorm(min_queue_delay);
  UpdateQueueDelayDevNormMax(max_one_way_delay - min_base_delay(),
                             pacing_window);
  UpdateQueueDelayAverage(
      std::min(min_queue_delay, last_min_queue_delay_sample_));
  last_min_queue_delay_sample_ = min_queue_delay;

  if (msg.feedback_time - last_base_delay_update_ >=
      params_.base_delay_history_update_interval.Get()) {
    base_delay_history_.Insert(next_base_delay_);
    last_base_delay_update_ = msg.feedback_time;
    next_base_delay_ = TimeDelta::PlusInfinity();
  }
}

void DelayBasedCongestionControl::UpdateQueueDelayAverage(
    TimeDelta min_qdelay_per_feedback) {
  // `queue_delay_avg_` is updated with a slow attack,fast decay EWMA
  // filter.
  if (min_qdelay_per_feedback < queue_delay_avg_) {
    queue_delay_avg_ = min_qdelay_per_feedback;
  } else {
    queue_delay_avg_ =
        params_.queue_delay_avg_g.Get() * min_qdelay_per_feedback +
        (1.0 - params_.queue_delay_avg_g.Get()) * queue_delay_avg_;
  }
}

void DelayBasedCongestionControl::UpdateQueueDelayDevNorm(
    TimeDelta packet_qdelay) {
  queue_delay_dev_norm_ =
      (1.0 - params_.queue_delay_dev_avg_g.Get()) * queue_delay_dev_norm_ +
      params_.queue_delay_dev_avg_g.Get() *
          std::clamp((packet_qdelay -
                      params_.queue_delay_dev_normalization.Get() / 4) /
                         params_.queue_delay_dev_normalization.Get(),
                     0.0, 0.2);
}

void DelayBasedCongestionControl::UpdateQueueDelayDevNormMax(
    TimeDelta packet_qdelay,
    TimeDelta pacing_window) {
  TimeDelta normalization =
      std::max(pacing_window, params_.queue_delay_dev_normalization.Get());
  queue_delay_dev_norm_max_ =
      (1.0 - params_.queue_delay_dev_avg_g.Get()) * queue_delay_dev_norm_max_ +
      params_.queue_delay_dev_avg_g.Get() *
          std::clamp((packet_qdelay - normalization / 2) / normalization, 0.0,
                     0.2);
}

void DelayBasedCongestionControl::UpdateSmoothedRtt(TimeDelta rtt_sample) {
  RTC_DCHECK(rtt_sample >= TimeDelta::Zero());
  // TimeDelta min_of_new_and_last_rtt_sample_ =
  //   std::min(rtt_sample, last_smoothed_rtt_sample_);
  // last_smoothed_rtt_sample_ = rtt_sample;
  if (last_smoothed_rtt_.IsZero()) {
    last_smoothed_rtt_ = rtt_sample;
  } else {
    double g = params_.smoothed_rtt_avg_g_up.Get();
    if (rtt_sample < last_smoothed_rtt_) {
      g = params_.smoothed_rtt_avg_g_down.Get();
    }
    last_smoothed_rtt_ = rtt_sample * g + last_smoothed_rtt_ * (1.0 - g);
  }
}

void DelayBasedCongestionControl::ResetQueueDelay() {
  last_base_delay_update_ = Timestamp::MinusInfinity();
  next_base_delay_ = TimeDelta::PlusInfinity();
  base_delay_history_.Reset();
  // Insert a start value to ensure GetMin returns a sensible value when empty.
  base_delay_history_.Insert(TimeDelta::PlusInfinity());

  min_queue_delay_above_threshold_start_ = Timestamp::MinusInfinity();
  last_update_qdelay_avg_time_ = Timestamp::MinusInfinity();
  queue_delay_avg_ = TimeDelta::PlusInfinity();
  queue_delay_dev_norm_ = 0.0;
}

DataSize DelayBasedCongestionControl::UpdateReferenceWindow(
    DataSize ref_window,
    double ref_window_mss_ratio) const {
  // `min_delay_based_bwe_`put a lower bound on the reference window.
  DataSize min_allowed_reference_window =
      min_delay_based_bwe_ * last_smoothed_rtt_;

  if (ref_window < min_allowed_reference_window) {
    return min_allowed_reference_window;
  }

  double backoff = l4s_alpha_v() / 2.0;  // Reduce by 50% if l4s_alpha_v = 1.0;
  backoff /= std::max(1.0, last_smoothed_rtt_ / params_.virtual_rtt);
  backoff *= std::max(0.5, 1.0 - ref_window_mss_ratio);

  return std::max(min_allowed_reference_window, (1 - backoff) * ref_window);
}

double DelayBasedCongestionControl::l4s_alpha_v() const {
  // 4.2.2.1
  double l4s_alpha_v =
      (queue_delay_avg_ - params_.queue_delay_target.Get() / 2) /
      (params_.queue_delay_target.Get() / 2);
  return std::clamp(l4s_alpha_v, 0.0, 1.0);
}

}  // namespace webrtc
