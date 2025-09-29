/*
 *  Copyright 2025 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/congestion_controller/scream/scream_v2.h"

#include <algorithm>
#include <vector>

#include "api/environment/environment.h"
#include "api/field_trials_view.h"
#include "api/transport/ecn_marking.h"
#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/checks.h"
#include "rtc_base/experiments/field_trial_parser.h"
#include "rtc_base/logging.h"

namespace webrtc {

namespace {

// Returns the size of packets that have been acked (including lost
// packets) and not marked as CE.
DataSize DataUnitsAckedAndNotMarked(const TransportPacketsFeedback& msg) {
  DataSize acked_not_marked = DataSize::Zero();
  for (const auto& packet : msg.PacketsWithFeedback()) {
    if (packet.ecn != EcnMarking::kCe) {
      acked_not_marked += packet.sent_packet.size;
    }
  }
  return acked_not_marked;
}

}  // namespace

ScreamV2::Parameters::Parameters(const FieldTrialsView& trials)
    : min_ref_wnd("MinRefWnd", DataSize::Bytes(3000)),
      l4s_avg_g("L4sAvgG", 1.0 / 16.0),
      max_segement_size("MaxSegmentSize", DataSize::Bytes(1000)),
      bytes_in_flight_head_room("BytesInFlightHeadRoom", 2.0),
      post_congestion_delay_rtts("PostCongestionDelayRtts", 100),
      multiplicative_increase_factor("MultiplicativeIncreaseFactor", 0.02),
      virtual_rtt("VirtualRtt", TimeDelta::Millis(25)) {
  ParseFieldTrial(
      {
          &min_ref_wnd,
          &l4s_avg_g,
          &max_segement_size,
          &bytes_in_flight_head_room,
          &post_congestion_delay_rtts,
          &multiplicative_increase_factor,
          &virtual_rtt,
      },
      trials.Lookup("WebRTC-BWE-ScreamV2"));
}

ScreamV2::ScreamV2(const Environment& env)
    : env_(env),
      params_(env_.field_trials()),
      ref_wnd_(params_.min_ref_wnd.Get()) {}

void ScreamV2::SetTargetBitrateConstraints(DataRate max, DataRate min) {
  RTC_DCHECK_GE(max, min);
  max_target_bitrate_ = max;
  min_target_bitrate_ = min;
}

DataRate ScreamV2::OnTransportPacketsFeedback(
    const TransportPacketsFeedback& msg) {
  UpdateL4SAlpha(msg);
  UpdateRefWndAndTargetRate(msg);
  return std::max(min_target_bitrate_, target_rate_);
}

void ScreamV2::UpdateL4SAlpha(const TransportPacketsFeedback& msg) {
  // 4.2.1.3.
  const std::vector<PacketResult>& received_packets =
      msg.ReceivedWithSendInfo();
  if (received_packets.empty()) {
    return;
  }
  data_units_delivered_this_rtt_ += received_packets.size();
  for (const auto& packet : received_packets) {
    if (packet.ecn == EcnMarking::kCe) {
      ++data_units_marked_this_rtt_;
      last_congestion_detected_time_ = msg.feedback_time;
    }
  }

  // l4s_alpha can be updated more frequently than every smoothed rtt.
  if (msg.feedback_time - last_l4s_alpha_update_ <
      std::min(params_.virtual_rtt.Get(), msg.smoothed_rtt)) {
    return;
  }
  last_l4s_alpha_update_ = msg.feedback_time;

  double fraction_marked = static_cast<double>(data_units_marked_this_rtt_) /
                           data_units_delivered_this_rtt_;
  l4s_alpha_ = params_.l4s_avg_g.Get() * fraction_marked +
               (1.0 - params_.l4s_avg_g.Get()) * l4s_alpha_;

  data_units_delivered_this_rtt_ = 0;
  data_units_marked_this_rtt_ = 0;
}

void ScreamV2::UpdateRefWndAndTargetRate(const TransportPacketsFeedback& msg) {
  max_data_in_flight_this_rtt_ =
      std::max(max_data_in_flight_this_rtt_, msg.data_in_flight);

  // ref_wnd_i may change due to reference window reduction. Thus
  // scl_cloe_to_ref_wnd_i is calculated here.
  double scl_close_to_ref_wnd_i = ref_wnd_scale_factor_close_to_ref_wnd_i();

  // TODO: webrtc:447037083 - Implement reference window reduction according
  // to 4.2.2.1.0

  // Increase ref_wnd.
  // 4.2.2.2.  Reference Window Increase
  DataSize increase = DataUnitsAckedAndNotMarked(msg) * ref_wnd_mss_ratio();

  // Limit increase for small RTTs
  if (msg.smoothed_rtt < params_.virtual_rtt.Get()) {
    double rtt_ratio = msg.smoothed_rtt / params_.virtual_rtt.Get();
    increase = increase * (rtt_ratio * rtt_ratio);
  }
  // Limit reference window increase when close to last the last inflection
  // point.
  increase = increase * std::max(0.25, scl_close_to_ref_wnd_i);
  // Limit reference window increase when the reference window close to
  // kMaxSegmentSize.
  increase = increase * std::max(0.5, 1.0 - ref_wnd_mss_ratio());

  // Limit multiplicative increase when congestion occured
  // recently and when reference window is close to the last
  // known inflection point
  double multiplicative_scl = ref_wnd_multiplicative_scale_factor();
  if (multiplicative_scl > 1.0) {
    // Use lower multiplicative scale factor if congestion was detected
    // recently.
    double post_congestion_scale =
        std::clamp((msg.feedback_time - last_congestion_detected_time_) /
                       (params_.post_congestion_delay_rtts.Get() *
                        std::max(params_.virtual_rtt.Get(), msg.smoothed_rtt)),
                   0.0, 1.0);
    multiplicative_scl = 1.0 + (multiplicative_scl - 1.0) *
                                   post_congestion_scale *
                                   scl_close_to_ref_wnd_i;
  }
  increase = increase * multiplicative_scl;

  // Increase ref_wnd only if bytes in flight is large enough
  // Quite a lot of slack is allowed here to avoid that bitrate locks to low
  // values. Increase is inhibited if max target bitrate is reached.
  DataSize max_allowed_ref_wnd = std::max(
      params_.max_segement_size.Get() +
          std::max(max_data_in_flight_this_rtt_, max_data_in_flight_prev_rtt_) *
              params_.bytes_in_flight_head_room.Get(),
      params_.min_ref_wnd.Get());

  if (target_rate_ < max_target_bitrate_) {
    ref_wnd_ = std::clamp(ref_wnd_ + increase, params_.min_ref_wnd.Get(),
                          max_allowed_ref_wnd);
  }

  // Scale down target rate slightly when the reference window is very
  // small compared to MSS
  double scale_down = 1.0 - std::clamp(ref_wnd_mss_ratio() - 0.1, 0.0, 0.2);
  // Avoid division by zero.
  TimeDelta rtt = std::max(msg.smoothed_rtt, TimeDelta::Millis(1));
  target_rate_ = std::clamp(scale_down * (ref_wnd_ / rtt), min_target_bitrate_,
                            max_target_bitrate_);

  RTC_LOG(LS_VERBOSE) << "ScreamV2: "
                      << " increase=" << increase
                      << " scl_close_to_ref_wnd_i= " << scl_close_to_ref_wnd_i
                      << " multiplicative_scl=" << multiplicative_scl
                      << " l4s_alpha=" << l4s_alpha_
                      << " smoothed_rtt=" << msg.smoothed_rtt
                      << " max_data_in_flight_this_rtt_="
                      << max_data_in_flight_this_rtt_
                      << " ref_wnd = " << ref_wnd_
                      << " ref_wnd_i_=" << ref_wnd_i_
                      << " target_rate_=" << target_rate_;

  // Reset Per ref_wnd update stats.
  if (msg.feedback_time - last_data_in_flight_update_ >=
      std::max(params_.virtual_rtt.Get(), msg.smoothed_rtt)) {
    last_data_in_flight_update_ = msg.feedback_time;
    max_data_in_flight_prev_rtt_ = max_data_in_flight_this_rtt_;
    max_data_in_flight_this_rtt_ = DataSize::Zero();
  }
}

}  // namespace webrtc
