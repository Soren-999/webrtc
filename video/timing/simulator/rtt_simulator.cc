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

namespace {
constexpr TimeDelta kRttUpdateInterval = TimeDelta::Millis(1000);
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
    state.update_task.Stop();
  }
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
  UpdateStreamRtts(rtt_calculator_.OnIncomingSenderReport(
      packet.sr, env_.clock().CurrentTime()));
}

void RttSimulator::OnIncomingReceiverReport(
    const LoggedRtcpPacketReceiverReport& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  UpdateStreamRtts(rtt_calculator_.OnIncomingReceiverReport(
      packet.rr, env_.clock().CurrentTime()));
}

void RttSimulator::OnIncomingExtendedReports(
    const LoggedRtcpPacketExtendedReports& packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  UpdateStreamRtts(rtt_calculator_.OnIncomingExtendedReports(
      packet.xr, env_.clock().CurrentTime()));
}

void RttSimulator::UpdateStreamRtts(
    const std::vector<RtcpRttCalculator::StreamRtt>& stream_rtts) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  for (const RtcpRttCalculator::StreamRtt& sample : stream_rtts) {
    auto [it, inserted] = ssrc_states_.try_emplace(sample.ssrc);
    it->second.last_updated = env_.clock().CurrentTime();
    it->second.last_rtt = sample.rtt;
    if (inserted) {
      // Start a new repeating task for this SSRC.
      it->second.update_task = RepeatingTaskHandle::DelayedStart(
          &simulator_queue_, kRttUpdateInterval,
          [this, ssrc = sample.ssrc]() {
            if (PeriodicStreamUpdate(ssrc)) {
              return kRttUpdateInterval;
            }
            return TimeDelta::PlusInfinity();
          },
          TaskQueueBase::DelayPrecision::kLow, &env_.clock());
    }
  }
}

void RttSimulator::OnRttUpdate(int64_t /*avg_rtt_ms*/, int64_t max_rtt_ms) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  simulated_rtt_cb_.OnMaxRttUpdate(TimeDelta::Millis(max_rtt_ms));
}

bool RttSimulator::PeriodicStreamUpdate(uint32_t ssrc) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  auto it = ssrc_states_.find(ssrc);
  RTC_DCHECK(it != ssrc_states_.end());

  Timestamp now = env_.clock().CurrentTime();

  // Stop the repeated task if no new RTT was received in the last minute.
  if (now - it->second.last_updated > kCleanupTimeout) {
    ssrc_states_.erase(it);
    return false;
  }

  // Report the stream RTT if it is new.
  if (it->second.last_updated > it->second.last_reported) {
    call_stats_.AsRtcpRttStats()->OnRttUpdate(it->second.last_rtt.ms());
    it->second.last_reported = it->second.last_updated;
  }
  return true;
}

}  // namespace webrtc::video_timing_simulator
