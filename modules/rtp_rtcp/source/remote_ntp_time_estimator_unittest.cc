/*
 *  Copyright (c) 2014 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/rtp_rtcp/include/remote_ntp_time_estimator.h"

#include <cstdint>
#include <optional>

#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "modules/rtp_rtcp/source/ntp_time_util.h"
#include "system_wrappers/include/clock.h"
#include "system_wrappers/include/ntp_time.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

constexpr TimeDelta kTestRtt = TimeDelta::Millis(10);
constexpr Timestamp kLocalClockInitialTime = Timestamp::Millis(123);
constexpr Timestamp kRemoteClockInitialTime = Timestamp::Millis(373);
constexpr uint32_t kTimestampOffset = 567;
constexpr int64_t kRemoteToLocalClockOffsetNtp =
    ToNtpUnits(kLocalClockInitialTime - kRemoteClockInitialTime);
// There can be small rounding differences when converting to the
// sub nano second precision of the NTP timestamps.
constexpr int64_t kEpsilon = 1;

class RemoteNtpTimeEstimatorTest : public ::testing::Test {
 protected:
  void AdvanceTime(TimeDelta delta) {
    local_clock_.AdvanceTime(delta);
    remote_clock_.AdvanceTime(delta);
  }

  uint32_t GetRemoteTimestamp() {
    return static_cast<uint32_t>(remote_clock_.TimeInMilliseconds()) * 90 +
           kTimestampOffset;
  }

  void SendRtcpSr() {
    uint32_t rtcp_timestamp = GetRemoteTimestamp();
    NtpTime ntp = remote_clock_.CurrentNtpTime();

    AdvanceTime(kTestRtt / 2);
    EXPECT_TRUE(estimator_.UpdateRtcpTimestamp(kTestRtt, ntp, rtcp_timestamp));
  }

  void SendRtcpSrInaccurately(TimeDelta ntp_error, TimeDelta networking_delay) {
    uint32_t rtcp_timestamp = GetRemoteTimestamp();
    int64_t ntp_error_fractions = ToNtpUnits(ntp_error);
    NtpTime ntp(static_cast<uint64_t>(remote_clock_.CurrentNtpTime()) +
                ntp_error_fractions);
    AdvanceTime(kTestRtt / 2 + networking_delay);
    EXPECT_TRUE(estimator_.UpdateRtcpTimestamp(kTestRtt, ntp, rtcp_timestamp));
  }

  SimulatedClock local_clock_{kLocalClockInitialTime};
  SimulatedClock remote_clock_{kRemoteClockInitialTime};
  RemoteNtpTimeEstimator estimator_{&local_clock_};
};

TEST_F(RemoteNtpTimeEstimatorTest, FailsWithoutValidNtpTime) {
  EXPECT_FALSE(
      estimator_.UpdateRtcpTimestamp(kTestRtt, NtpTime(), /*rtp_timestamp=*/0));
}

TEST_F(RemoteNtpTimeEstimatorTest, Estimate) {
  // Remote peer sends first RTCP SR.
  SendRtcpSr();

  // Remote sends a RTP packet.
  AdvanceTime(TimeDelta::Millis(15));
  uint32_t rtp_timestamp = GetRemoteTimestamp();
  int64_t capture_ntp_time_ms = local_clock_.CurrentNtpInMilliseconds();

  // Local peer needs at least 2 RTCP SR to calculate the capture time.
  const int64_t kNotEnoughRtcpSr = -1;
  EXPECT_EQ(kNotEnoughRtcpSr, estimator_.Estimate(rtp_timestamp));
  EXPECT_EQ(estimator_.EstimateRemoteToLocalClockOffset(), std::nullopt);

  AdvanceTime(TimeDelta::Millis(800));
  // Remote sends second RTCP SR.
  SendRtcpSr();

  AdvanceTime(TimeDelta::Millis(800));
  // Remote sends third RTCP SR.
  SendRtcpSr();

  // Local peer gets enough RTCP SR to calculate the capture time.
  EXPECT_EQ(capture_ntp_time_ms, estimator_.Estimate(rtp_timestamp));
  EXPECT_NEAR(*estimator_.EstimateRemoteToLocalClockOffset(),
              kRemoteToLocalClockOffsetNtp, kEpsilon);
}

TEST_F(RemoteNtpTimeEstimatorTest, AveragesErrorsOut) {
  // Remote peer sends first 10 RTCP SR without errors.
  for (int i = 0; i < 10; ++i) {
    AdvanceTime(TimeDelta::Seconds(1));
    SendRtcpSr();
  }

  AdvanceTime(TimeDelta::Millis(150));
  uint32_t rtp_timestamp = GetRemoteTimestamp();
  int64_t capture_ntp_time_ms = local_clock_.CurrentNtpInMilliseconds();
  // Local peer gets enough RTCP SR to calculate the capture time.
  EXPECT_EQ(capture_ntp_time_ms, estimator_.Estimate(rtp_timestamp));
  EXPECT_NEAR(kRemoteToLocalClockOffsetNtp,
              *estimator_.EstimateRemoteToLocalClockOffset(), kEpsilon);

  // Remote sends corrupted RTCP SRs
  AdvanceTime(TimeDelta::Seconds(1));
  SendRtcpSrInaccurately(/*ntp_error=*/TimeDelta::Millis(2),
                         /*networking_delay=*/TimeDelta::Millis(-1));
  AdvanceTime(TimeDelta::Seconds(1));
  SendRtcpSrInaccurately(/*ntp_error=*/TimeDelta::Millis(-2),
                         /*networking_delay=*/TimeDelta::Millis(1));

  // New RTP packet to estimate timestamp.
  AdvanceTime(TimeDelta::Millis(150));
  rtp_timestamp = GetRemoteTimestamp();
  capture_ntp_time_ms = local_clock_.CurrentNtpInMilliseconds();

  // Errors should be averaged out.
  EXPECT_EQ(capture_ntp_time_ms, estimator_.Estimate(rtp_timestamp));
  EXPECT_NEAR(kRemoteToLocalClockOffsetNtp,
              *estimator_.EstimateRemoteToLocalClockOffset(), kEpsilon);
}

TEST_F(RemoteNtpTimeEstimatorTest, EstimateWithRrtrAndDlrrRtt) {
  // 1. Simulate receiver sending RRTR.
  const NtpTime T1 = local_clock_.CurrentNtpTime();

  // 2. Simulate sender receiving RRTR and sending DLRR.
  // Assume a one-way delay of 10ms and a remote processing delay of 5ms.
  const TimeDelta kOneWayDelay = TimeDelta::Millis(10);
  const TimeDelta kRemoteProcessingDelay = TimeDelta::Millis(5);

  AdvanceTime(kOneWayDelay);            // Remote receives RRTR at T2.
  AdvanceTime(kRemoteProcessingDelay);  // Remote sends DLRR at T3.

  // 3. Receiver receives DLRR.
  AdvanceTime(kOneWayDelay);  // Local receives DLRR at T4.
  const NtpTime T4 = local_clock_.CurrentNtpTime();

  // RTT calculation (as done in RTCPReceiver::HandleXrDlrrReportBlock):
  // RTT = (T4 - T1) - (T3 - T2)
  const uint32_t last_rr = CompactNtp(T1);
  const uint32_t delay_since_last_rr =
      SaturatedToCompactNtp(kRemoteProcessingDelay);
  const uint32_t now_ntp = CompactNtp(T4);
  const uint32_t rtt_compact = now_ntp - delay_since_last_rr - last_rr;
  const TimeDelta rtt = CompactNtpRttToTimeDelta(rtt_compact);

  // Expect RTT to be approximately 20ms (2 * kOneWayDelay).
  EXPECT_NEAR(rtt.ms(), 20, 1);

  // 4. Remote sends Sender Report.
  AdvanceTime(TimeDelta::Millis(100));
  const uint32_t rtp_sr = GetRemoteTimestamp();
  const NtpTime ntp_sr = remote_clock_.CurrentNtpTime();

  // 5. Receiver receives SR.
  AdvanceTime(kOneWayDelay);

  // 6. Update estimator with RTT from DLRR and SR.
  EXPECT_TRUE(estimator_.UpdateRtcpTimestamp(rtt, ntp_sr, rtp_sr));

  // Local peer needs at least 2 RTCP SR to calculate the capture time.
  EXPECT_EQ(estimator_.EstimateRemoteToLocalClockOffset(), std::nullopt);

  // 7. Second SR update.
  AdvanceTime(TimeDelta::Millis(800));
  const uint32_t rtp_sr_2 = GetRemoteTimestamp();
  const NtpTime ntp_sr_2 = remote_clock_.CurrentNtpTime();
  AdvanceTime(kOneWayDelay);
  EXPECT_TRUE(estimator_.UpdateRtcpTimestamp(rtt, ntp_sr_2, rtp_sr_2));

  // 8. Third SR update.
  AdvanceTime(TimeDelta::Millis(800));
  const uint32_t rtp_sr_3 = GetRemoteTimestamp();
  const NtpTime ntp_sr_3 = remote_clock_.CurrentNtpTime();
  AdvanceTime(kOneWayDelay);
  EXPECT_TRUE(estimator_.UpdateRtcpTimestamp(rtt, ntp_sr_3, rtp_sr_3));

  // 9. Verify that the estimated offset is correct.
  // There can be small rounding differences when converting to the
  // sub nano second precision of the NTP timestamps.
  // Epsilon is increased here compared to other tests because RTT is calculated
  // using compact NTP representation (1/2^16 sec precision) which introduces
  // more rounding errors.
  constexpr int64_t kDlrrEpsilon = 10000;
  EXPECT_NEAR(*estimator_.EstimateRemoteToLocalClockOffset(),
              kRemoteToLocalClockOffsetNtp, kDlrrEpsilon);
}

}  // namespace
}  // namespace webrtc
