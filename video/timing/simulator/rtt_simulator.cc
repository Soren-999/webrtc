/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/rtt_simulator.h"

#include <cstdint>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_base.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/events/logged_rtp_rtcp.h"
#include "rtc_base/task_utils/repeating_task.h"
#include "video/call_stats2.h"
#include "video/timing/simulator/rtcp_rtt_calculator.h"

namespace webrtc::video_timing_simulator {

RttSimulator::RttSimulator(const Environment& env,
                           TaskQueueBase* simulator_queue,
                           SimulatedRttCallback* callback)
    : env_(env),
      call_stats_(&env_.clock(), simulator_queue),
      simulated_rtt_cb_(*callback) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  call_stats_.RegisterStatsObserver(this);
  call_stats_.EnsureStarted();

  rtt_update_task_ = RepeatingTaskHandle::DelayedStart(
      simulator_queue, TimeDelta::Seconds(1),
      [this]() {
        RTC_DCHECK_RUN_ON(&sequence_checker_);
        Timestamp check_since =
            env_.clock().CurrentTime() - TimeDelta::Seconds(1);

        // Age out stale samples to mirror RTCPReceiver's check_since behavior
        absl::erase_if(last_rtts_by_ssrc_, [check_since](const auto& kv) {
          return kv.second.last_updated < check_since;
        });

        for (const auto& [ssrc, record] : last_rtts_by_ssrc_) {
          if (record.rtt.IsFinite() && record.rtt >= TimeDelta::Zero()) {
            call_stats_.AsRtcpRttStats()->OnRttUpdate(record.rtt.ms());
          }
        }
        return TimeDelta::Seconds(1);
      },
      TaskQueueBase::DelayPrecision::kLow, &env_.clock());
}

RttSimulator::~RttSimulator() {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  rtt_update_task_.Stop();
  call_stats_.DeregisterStatsObserver(this);
}

void RttSimulator::OnOutgoingSenderReport(
    const LoggedRtcpPacketSenderReport& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  rtt_calculator_.OnOutgoingSenderReport(packet.sr, packet.log_time());
}

void RttSimulator::OnOutgoingExtendedReports(
    const LoggedRtcpPacketExtendedReports& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  rtt_calculator_.OnOutgoingExtendedReports(packet.xr, packet.log_time());
}

void RttSimulator::OnIncomingSenderReport(
    const LoggedRtcpPacketSenderReport& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  Timestamp now = packet.log_time();
  UpdateRtts(rtt_calculator_.OnIncomingSenderReport(packet.sr, now), now);
}

void RttSimulator::OnIncomingReceiverReport(
    const LoggedRtcpPacketReceiverReport& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  Timestamp now = packet.log_time();
  UpdateRtts(rtt_calculator_.OnIncomingReceiverReport(packet.rr, now), now);
}

void RttSimulator::OnIncomingExtendedReports(
    const LoggedRtcpPacketExtendedReports& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  Timestamp now = packet.log_time();
  UpdateRtts(rtt_calculator_.OnIncomingExtendedReports(packet.xr, now), now);
}

void RttSimulator::UpdateRtts(const std::vector<RttSample>& rtts,
                              Timestamp now) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  if (rtts.empty()) {
    return;
  }

  for (const RttSample& sample : rtts) {
    last_rtts_by_ssrc_[sample.ssrc] = {sample.rtt, now};
  }
}

void RttSimulator::OnRttUpdate(int64_t /*avg_rtt_ms*/, int64_t max_rtt_ms) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  simulated_rtt_cb_.OnMaxRttUpdate(TimeDelta::Millis(max_rtt_ms));
}

}  // namespace webrtc::video_timing_simulator
