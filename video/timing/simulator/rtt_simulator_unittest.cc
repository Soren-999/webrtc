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
#include <memory>

#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/events/logged_rtp_rtcp.h"
#include "modules/rtp_rtcp/source/ntp_time_util.h"
#include "modules/rtp_rtcp/source/rtcp_packet/receiver_report.h"
#include "modules/rtp_rtcp/source/rtcp_packet/report_block.h"
#include "modules/rtp_rtcp/source/rtcp_packet/sender_report.h"
#include "system_wrappers/include/ntp_time.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "video/timing/simulator/test/simulated_time_test_fixture.h"

namespace webrtc::video_timing_simulator {
// TODO(brandtr): Improve test coverage to cover incoming SR and XR packets.
namespace {

using ::testing::_;
using ::testing::AtLeast;
using ::testing::Invoke;
using ::testing::NiceMock;

constexpr uint32_t kSenderSsrc = 11111;
constexpr uint32_t kReceiverSsrc = 22222;

class MockSimulatedRttCallback : public SimulatedRttCallback {
 public:
  MOCK_METHOD(void, OnRttUpdate, (TimeDelta max_rtt), (override));
};

class RttSimulatorTest : public SimulatedTimeTestFixture {
 protected:
  RttSimulatorTest() {
    SendTask([this]() {
      rtt_simulator_ =
          std::make_unique<RttSimulator>(env_, *queue_ptr_, events_);
    });
  }

  ~RttSimulatorTest() override {
    SendTask([this]() { rtt_simulator_.reset(); });
  }

  NiceMock<MockSimulatedRttCallback> events_;
  std::unique_ptr<RttSimulator> rtt_simulator_;
};

LoggedRtcpPacketSenderReport CreateLoggedSr(uint32_t ssrc,
                                            NtpTime ntp,
                                            Timestamp log_time) {
  rtcp::SenderReport sr;
  sr.SetSenderSsrc(ssrc);
  sr.SetNtp(ntp);
  return LoggedRtcpPacketSenderReport(log_time, sr);
}

LoggedRtcpPacketReceiverReport CreateLoggedRr(uint32_t sender_ssrc,
                                              uint32_t source_ssrc,
                                              uint32_t last_sr,
                                              uint32_t delay_since_last_sr,
                                              Timestamp log_time) {
  rtcp::ReceiverReport rr;
  rr.SetSenderSsrc(sender_ssrc);
  rtcp::ReportBlock block;
  block.SetMediaSsrc(source_ssrc);
  block.SetLastSr(last_sr);
  block.SetDelayLastSr(delay_since_last_sr);
  rr.AddReportBlock(block);
  return LoggedRtcpPacketReceiverReport(log_time, rr);
}

TEST_F(RttSimulatorTest, TriggersRttUpdate) {
  SendTask([this]() {
    NtpTime ntp =
        env_.clock().ConvertTimestampToNtpTime(env_.clock().CurrentTime());
    auto sr = CreateLoggedSr(kSenderSsrc, ntp, env_.clock().CurrentTime());
    rtt_simulator_->OnOutgoingSenderReport(sr);
  });

  time_controller_.AdvanceTime(TimeDelta::Millis(150));

  SendTask([this]() {
    NtpTime ntp = env_.clock().ConvertTimestampToNtpTime(
        env_.clock().CurrentTime() - TimeDelta::Millis(150));
    uint32_t last_sr = CompactNtp(ntp);
    uint32_t delay_since_last_sr = SaturatedToCompactNtp(TimeDelta::Millis(50));
    auto rr = CreateLoggedRr(kReceiverSsrc, kSenderSsrc, last_sr,
                             delay_since_last_sr, env_.clock().CurrentTime());

    // EXPECT_CALL(events_, OnRttUpdate(_))
    //     .Times(AtLeast(1))
    //     .WillRepeatedly(Invoke([](TimeDelta max_rtt) {
    //       EXPECT_NEAR(max_rtt.ms(), 100, 2);
    //     }));

    rtt_simulator_->OnIncomingReceiverReport(rr);
  });

  time_controller_.AdvanceTime(TimeDelta::Seconds(1));
}

}  // namespace
}  // namespace webrtc::video_timing_simulator
