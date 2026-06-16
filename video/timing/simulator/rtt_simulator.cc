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

#include "absl/base/nullability.h"
#include "absl/container/flat_hash_map.h"
#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_base.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/events/logged_rtp_rtcp.h"
#include "rtc_base/checks.h"
#include "rtc_base/task_utils/repeating_task.h"
#include "video/call_stats2.h"
#include "video/timing/simulator/rtcp_rtt_calculator.h"

namespace webrtc::video_timing_simulator {

namespace {
constexpr TimeDelta kRttReportInterval = TimeDelta::Seconds(1);
constexpr TimeDelta kCleanupTimeout = TimeDelta::Minutes(1);
}  // namespace

RttSimulator::RttSimulator(const Environment& env,
                           TaskQueueBase* absl_nonnull simulator_queue,
                           SimulatedRttCallback* absl_nonnull callback)
    : env_(env),
      simulator_queue_(*simulator_queue),
      call_stats_(&env_.clock(), &simulator_queue_),
      simulated_rtt_cb_(*callback) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  call_stats_.RegisterStatsObserver(this);
  call_stats_.EnsureStarted();
}

RttSimulator::~RttSimulator() {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  for (auto& [ssrc, state] : ssrc_states_) {
    state.reporting_task.Stop();
  }
  ssrc_states_.clear();
  call_stats_.DeregisterStatsObserver(this);
}

void RttSimulator::OnOutgoingSenderReport(
    const LoggedRtcpPacketSenderReport& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  rtt_calculator_.OnOutgoingSenderReport(packet.sr, env_.clock().CurrentTime());
}

void RttSimulator::OnOutgoingExtendedReports(
    const LoggedRtcpPacketExtendedReports& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  rtt_calculator_.OnOutgoingExtendedReports(packet.xr,
                                            env_.clock().CurrentTime());
}

void RttSimulator::OnIncomingSenderReport(
    const LoggedRtcpPacketSenderReport& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  CalculatedStreamRtts(rtt_calculator_.OnIncomingSenderReport(
      packet.sr, env_.clock().CurrentTime()));
}

void RttSimulator::OnIncomingReceiverReport(
    const LoggedRtcpPacketReceiverReport& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  CalculatedStreamRtts(rtt_calculator_.OnIncomingReceiverReport(
      packet.rr, env_.clock().CurrentTime()));
}

void RttSimulator::OnIncomingExtendedReports(
    const LoggedRtcpPacketExtendedReports& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  CalculatedStreamRtts(rtt_calculator_.OnIncomingExtendedReports(
      packet.xr, env_.clock().CurrentTime()));
}

void RttSimulator::CalculatedStreamRtts(
    const std::vector<RtcpRttCalculator::StreamRtt>& stream_rtts) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  for (const RtcpRttCalculator::StreamRtt& sample : stream_rtts) {
    auto [it, inserted] = ssrc_states_.try_emplace(sample.ssrc);
    it->second.last_rtt = sample.rtt;
    it->second.last_calculated = env_.clock().CurrentTime();
    if (inserted) {
      // This was a new stream, start a new repeating task.
      it->second.reporting_task = RepeatingTaskHandle::DelayedStart(
          &simulator_queue_, kRttReportInterval,
          [this, ssrc = sample.ssrc]() {
            RTC_DCHECK_RUN_ON(&sequence_checker_);
            if (!PeriodicStreamReport(ssrc)) {
              ssrc_states_.erase(ssrc);
              // Do not schedule another task.
              return TimeDelta::PlusInfinity();
            }
            return kRttReportInterval;
          },
          TaskQueueBase::DelayPrecision::kLow, &env_.clock());
    }
  }
}

void RttSimulator::OnRttUpdate(int64_t /*avg_rtt_ms*/, int64_t max_rtt_ms) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  simulated_rtt_cb_.OnMaxRttUpdate(TimeDelta::Millis(max_rtt_ms));
}

bool RttSimulator::PeriodicStreamReport(uint32_t ssrc) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);

  Timestamp now = env_.clock().CurrentTime();

  auto it = ssrc_states_.find(ssrc);
  RTC_DCHECK(it != ssrc_states_.end());

  // Time out streams that haven't been calculated recently.
  RTC_DCHECK_GE(now, it->second.last_calculated);
  if (now - it->second.last_calculated > kCleanupTimeout) {
    return false;
  }

  // Report `last_rtt`, if we haven't already.
  if (it->second.last_calculated > it->second.last_reported) {
    call_stats_.AsRtcpRttStats()->OnRttUpdate(it->second.last_rtt.ms());
    it->second.last_reported = it->second.last_calculated;
  }
  return true;
}

}  // namespace webrtc::video_timing_simulator
