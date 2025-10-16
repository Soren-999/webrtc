/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/decodability_simulator.h"

#include <memory>
#include <string>

#include "absl/strings/string_view.h"
#include "api/units/data_size.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "rtc_base/checks.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/testsupport/file_utils.h"

namespace webrtc::video_timing_simulator {
namespace {

using ::testing::Eq;
using ::testing::SizeIs;

constexpr absl::string_view kResourcePathBase = "video/timing/simulator/";
constexpr absl::string_view kRtcEventLogExtension = "rtceventlog";

std::unique_ptr<ParsedRtcEventLog> ParseFile(absl::string_view file_name) {
  auto parsed_log = std::make_unique<ParsedRtcEventLog>();
  std::string file_path =
      std::string(kResourcePathBase) + std::string(file_name);
  ParsedRtcEventLog::ParseStatus status = parsed_log->ParseFile(
      test::ResourcePath(file_path, kRtcEventLogExtension));
  RTC_CHECK(status.ok());
  return parsed_log;
}

// TODO: b/423646186 - Add tests for logs with losses.

TEST(DecodabilitySimulatorTest, VideoRecvVp8) {
  std::unique_ptr<ParsedRtcEventLog> parsed_log =
      ParseFile("video_recv_vp8_pt96");

  DecodabilitySimulator simulator;
  DecodabilitySimulator::Results results = simulator.Simulate(*parsed_log);

  EXPECT_THAT(results.streams, SizeIs(1));

  const auto& stream = results.streams.front();
  EXPECT_THAT(stream.ssrc, Eq(3965119250));
  EXPECT_THAT(stream.frames, SizeIs(650));

  // Spot check the last frame.
  const auto& last_frame = stream.frames.back();
  EXPECT_THAT(last_frame.size, Eq(DataSize::Bytes(5582)));
  EXPECT_THAT(last_frame.payload_type, Eq(96));
  EXPECT_THAT(last_frame.rtp_timestamp, Eq(2498236561));
  EXPECT_THAT(last_frame.ssrc, stream.ssrc);
  EXPECT_THAT(last_frame.frame_id, Eq(649));
  EXPECT_THAT(last_frame.is_keyframe, Eq(false));
  EXPECT_THAT(last_frame.first_packet_arrival,
              Eq(Timestamp::Millis(100964184)));
  EXPECT_THAT(last_frame.last_packet_arrival, Eq(Timestamp::Millis(100964194)));
  EXPECT_THAT(last_frame.assembled_timestamp,
              Eq(last_frame.last_packet_arrival));
  EXPECT_THAT(last_frame.decodable_timestamp,
              Eq(last_frame.last_packet_arrival));
}

TEST(DecodabilitySimulatorTest, VideoRecvVp9) {
  std::unique_ptr<ParsedRtcEventLog> parsed_log =
      ParseFile("video_recv_vp9_pt98");

  DecodabilitySimulator simulator;
  DecodabilitySimulator::Results results = simulator.Simulate(*parsed_log);

  EXPECT_THAT(results.streams, SizeIs(1));

  const auto& stream = results.streams.front();
  EXPECT_THAT(stream.ssrc, Eq(2849747025));
  EXPECT_THAT(stream.frames, SizeIs(1493));

  // Spot check the last frame.
  const auto& last_frame = stream.frames.back();
  EXPECT_THAT(last_frame.size, Eq(DataSize::Bytes(6265)));
  EXPECT_THAT(last_frame.payload_type, Eq(98));
  EXPECT_THAT(last_frame.rtp_timestamp, Eq(2236817278));
  EXPECT_THAT(last_frame.ssrc, stream.ssrc);
  EXPECT_THAT(last_frame.frame_id, Eq(1493));
  EXPECT_THAT(last_frame.is_keyframe, Eq(false));
  EXPECT_THAT(last_frame.first_packet_arrival, Eq(Timestamp::Millis(98768274)));
  EXPECT_THAT(last_frame.last_packet_arrival, Eq(Timestamp::Millis(98768284)));
  EXPECT_THAT(last_frame.assembled_timestamp,
              Eq(last_frame.last_packet_arrival));
  EXPECT_THAT(last_frame.decodable_timestamp,
              Eq(last_frame.last_packet_arrival));
}

TEST(DecodabilitySimulatorTest, VideoRecvAv1) {
  std::unique_ptr<ParsedRtcEventLog> parsed_log =
      ParseFile("video_recv_av1_pt45");

  DecodabilitySimulator simulator;
  DecodabilitySimulator::Results results = simulator.Simulate(*parsed_log);

  EXPECT_THAT(results.streams, SizeIs(1));

  const auto& stream = results.streams.front();
  EXPECT_THAT(stream.ssrc, Eq(2805827407));
  EXPECT_THAT(stream.frames, SizeIs(1412));

  // Spot check the last frame.
  const auto& last_frame = stream.frames.back();
  EXPECT_THAT(last_frame.size, Eq(DataSize::Bytes(17559)));
  EXPECT_THAT(last_frame.payload_type, Eq(45));
  EXPECT_THAT(last_frame.rtp_timestamp, Eq(2213216087));
  EXPECT_THAT(last_frame.ssrc, stream.ssrc);
  EXPECT_THAT(last_frame.frame_id, Eq(1411));
  EXPECT_THAT(last_frame.is_keyframe, Eq(false));
  EXPECT_THAT(last_frame.first_packet_arrival, Eq(Timestamp::Millis(98868810)));
  EXPECT_THAT(last_frame.last_packet_arrival, Eq(Timestamp::Millis(98868830)));
  EXPECT_THAT(last_frame.assembled_timestamp,
              Eq(last_frame.last_packet_arrival));
  EXPECT_THAT(last_frame.decodable_timestamp,
              Eq(last_frame.last_packet_arrival));
}

TEST(DecodabilitySimulatorTest, VideoRecvSequentialJoinVp8Vp9Av1) {
  std::unique_ptr<ParsedRtcEventLog> parsed_log =
      ParseFile("video_recv_sequential_join_vp8_vp9_av1");

  DecodabilitySimulator simulator;
  DecodabilitySimulator::Results results = simulator.Simulate(*parsed_log);

  const auto& streams = results.streams;
  EXPECT_THAT(streams, SizeIs(3));

  EXPECT_THAT(streams[0].ssrc, Eq(2827012235));
  EXPECT_THAT(streams[0].frames, SizeIs(1746));
  EXPECT_THAT(streams[1].ssrc, Eq(1651489786));
  EXPECT_THAT(streams[1].frames, SizeIs(1157));
  EXPECT_THAT(streams[2].ssrc, Eq(1934275846));
  EXPECT_THAT(streams[2].frames, SizeIs(361));
}

}  // namespace
}  // namespace webrtc::video_timing_simulator
