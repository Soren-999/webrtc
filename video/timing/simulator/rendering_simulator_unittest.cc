/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/rendering_simulator.h"

#include <memory>

#include "absl/strings/string_view.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "video/timing/simulator/test/parsed_rtc_event_log_from_resources.h"

namespace webrtc::video_timing_simulator {
namespace {

using ::testing::Eq;
using ::testing::SizeIs;

// TODO: b/423646186 - Add tests for logs with losses.

TEST(RenderingSimulatorTest, VideoRecvVp8) {
  std::unique_ptr<ParsedRtcEventLog> parsed_log =
      ParsedRtcEventLogFromResources("video_recv_vp8_pt96");

  RenderingSimulator::Config config{.name = "vp8"};
  RenderingSimulator simulator(config);
  RenderingSimulator::Results results = simulator.Simulate(*parsed_log);

  EXPECT_THAT(results.config_name, Eq("vp8"));
  ASSERT_THAT(results.streams, SizeIs(1));
  const auto& stream = results.streams.front();
  EXPECT_THAT(stream.creation_timestamp, Eq(Timestamp::Millis(100942625)));
  EXPECT_THAT(stream.ssrc, Eq(3965119250));
  EXPECT_THAT(stream.frames, SizeIs(650));

  // Spot check the second to last frame.
  // (The last frame is actually non-decodable due to a VideoReceiveStream2
  // recreation in the log.)
  const auto& last_frame = stream.frames[stream.frames.size() - 2];
  // Frame information.
  EXPECT_THAT(last_frame.num_packets, Eq(7));
  EXPECT_THAT(last_frame.size, Eq(DataSize::Bytes(7669)));
  // RTP header information.
  EXPECT_THAT(last_frame.payload_type, Eq(96));
  EXPECT_THAT(last_frame.rtp_timestamp, Eq(2498233591));
  EXPECT_THAT(last_frame.unwrapped_rtp_timestamp, Eq(2498233591));
  // Dependency descriptor information.
  EXPECT_THAT(last_frame.frame_id, Eq(648));
  EXPECT_THAT(last_frame.spatial_id, Eq(0));
  EXPECT_THAT(last_frame.temporal_id, Eq(0));
  EXPECT_THAT(last_frame.num_references, Eq(1));
  // Packet timestamps.
  EXPECT_THAT(last_frame.first_packet_arrival_timestamp,
              Eq(Timestamp::Millis(100964151)));
  EXPECT_THAT(last_frame.last_packet_arrival_timestamp,
              Eq(Timestamp::Millis(100964166)));
  // Frame timestamps.
  EXPECT_THAT(last_frame.assembled_timestamp,
              Eq(last_frame.last_packet_arrival_timestamp));
  EXPECT_THAT(last_frame.render_timestamp, Eq(Timestamp::Millis(100964193)));
  EXPECT_THAT(last_frame.decoded_timestamp,
              Eq(Timestamp::Micros(100964182726)));
  EXPECT_THAT(last_frame.rendered_timestamp,
              Eq(Timestamp::Micros(100964182726)));
  EXPECT_THAT(last_frame.frames_dropped, Eq(0));
  EXPECT_THAT(last_frame.jitter_buffer_minimum_delay,
              Eq(TimeDelta::Micros(18861)));
  EXPECT_THAT(last_frame.jitter_buffer_target_delay,
              Eq(TimeDelta::Micros(18861)));
  EXPECT_THAT(last_frame.jitter_buffer_delay, Eq(TimeDelta::Micros(31726)));
}

TEST(RenderingSimulatorTest, VideoRecvVp9) {
  std::unique_ptr<ParsedRtcEventLog> parsed_log =
      ParsedRtcEventLogFromResources("video_recv_vp9_pt98");

  RenderingSimulator::Config config{.name = "vp9"};
  RenderingSimulator simulator(config);
  RenderingSimulator::Results results = simulator.Simulate(*parsed_log);

  EXPECT_THAT(results.config_name, Eq("vp9"));
  ASSERT_THAT(results.streams, SizeIs(1));
  const auto& stream = results.streams.front();
  EXPECT_THAT(stream.ssrc, Eq(2849747025));
  EXPECT_THAT(stream.frames, SizeIs(1493));

  // Spot check the last frame.
  const auto& last_frame = stream.frames.back();
  // Frame information.
  EXPECT_THAT(last_frame.num_packets, Eq(6));
  EXPECT_THAT(last_frame.size, Eq(DataSize::Bytes(6265)));
  // RTP header information.
  EXPECT_THAT(last_frame.payload_type, Eq(98));
  EXPECT_THAT(last_frame.rtp_timestamp, Eq(2236817278));
  EXPECT_THAT(last_frame.unwrapped_rtp_timestamp, Eq(2236817278));
  // Dependency descriptor information.
  EXPECT_THAT(last_frame.frame_id, Eq(1493));
  EXPECT_THAT(last_frame.spatial_id, Eq(0));
  EXPECT_THAT(last_frame.temporal_id, Eq(1));
  EXPECT_THAT(last_frame.num_references, Eq(1));
  // Packet timestamps.
  EXPECT_THAT(last_frame.first_packet_arrival_timestamp,
              Eq(Timestamp::Millis(98768274)));
  EXPECT_THAT(last_frame.last_packet_arrival_timestamp,
              Eq(Timestamp::Millis(98768284)));
  // Frame timestamps.
  EXPECT_THAT(last_frame.assembled_timestamp,
              Eq(last_frame.last_packet_arrival_timestamp));
  EXPECT_THAT(last_frame.render_timestamp, Eq(Timestamp::Millis(98768325)));
  EXPECT_THAT(last_frame.decoded_timestamp, Eq(Timestamp::Micros(98768315261)));
  EXPECT_THAT(last_frame.rendered_timestamp,
              Eq(Timestamp::Micros(98768315261)));
  // Jitter buffer state.
  EXPECT_THAT(last_frame.frames_dropped, Eq(0));
  EXPECT_THAT(last_frame.jitter_buffer_minimum_delay,
              Eq(TimeDelta::Micros(26611)));
  EXPECT_THAT(last_frame.jitter_buffer_target_delay,
              Eq(TimeDelta::Micros(26611)));
  EXPECT_THAT(last_frame.jitter_buffer_delay, Eq(TimeDelta::Micros(41261)));
}

TEST(RenderingSimulatorTest, VideoRecvAv1) {
  std::unique_ptr<ParsedRtcEventLog> parsed_log =
      ParsedRtcEventLogFromResources("video_recv_av1_pt45");

  RenderingSimulator::Config config{.name = "av1"};
  RenderingSimulator simulator(config);
  RenderingSimulator::Results results = simulator.Simulate(*parsed_log);

  EXPECT_THAT(results.config_name, Eq("av1"));
  ASSERT_THAT(results.streams, SizeIs(1));
  const auto& stream = results.streams.front();
  EXPECT_THAT(stream.ssrc, Eq(2805827407));
  EXPECT_THAT(stream.frames, SizeIs(1412));

  // Spot check the second to last frame.
  // (The last frame is actually non-decodable due to a VideoReceiveStream2
  // recreation in the log.)
  const auto& last_frame = stream.frames[stream.frames.size() - 2];
  // Frame information.
  EXPECT_THAT(last_frame.num_packets, Eq(11));
  EXPECT_THAT(last_frame.size, Eq(DataSize::Bytes(12705)));
  // RTP header information.
  EXPECT_THAT(last_frame.payload_type, Eq(45));
  EXPECT_THAT(last_frame.rtp_timestamp, Eq(2213213027));
  EXPECT_THAT(last_frame.unwrapped_rtp_timestamp, Eq(2213213027));
  // Dependency descriptor information.
  EXPECT_THAT(last_frame.frame_id, Eq(1410));
  EXPECT_THAT(last_frame.spatial_id, Eq(0));
  EXPECT_THAT(last_frame.temporal_id, Eq(0));
  EXPECT_THAT(last_frame.num_references, Eq(1));
  // Packet timestamps.
  EXPECT_THAT(last_frame.first_packet_arrival_timestamp,
              Eq(Timestamp::Millis(98868775)));
  EXPECT_THAT(last_frame.last_packet_arrival_timestamp,
              Eq(Timestamp::Millis(98868790)));
  // Frame timestamps.
  EXPECT_THAT(last_frame.assembled_timestamp,
              Eq(last_frame.last_packet_arrival_timestamp));
  EXPECT_THAT(last_frame.render_timestamp, Eq(Timestamp::Millis(98868822)));
  EXPECT_THAT(last_frame.decoded_timestamp, Eq(Timestamp::Micros(98868811531)));
  EXPECT_THAT(last_frame.rendered_timestamp,
              Eq(Timestamp::Micros(98868811531)));
  EXPECT_THAT(last_frame.frames_dropped, Eq(0));
  EXPECT_THAT(last_frame.jitter_buffer_minimum_delay,
              Eq(TimeDelta::Micros(23864)));
  EXPECT_THAT(last_frame.jitter_buffer_target_delay,
              Eq(TimeDelta::Micros(23864)));
  EXPECT_THAT(last_frame.jitter_buffer_delay, Eq(TimeDelta::Micros(36531)));
}

TEST(RenderingSimulatorTest, VideoRecvSequentialJoinVp8Vp9Av1) {
  std::unique_ptr<ParsedRtcEventLog> parsed_log =
      ParsedRtcEventLogFromResources("video_recv_sequential_join_vp8_vp9_av1");

  RenderingSimulator::Config config;
  RenderingSimulator simulator(config);
  RenderingSimulator::Results results = simulator.Simulate(*parsed_log);

  const auto& streams = results.streams;
  ASSERT_THAT(streams, SizeIs(3));

  EXPECT_THAT(streams[0].ssrc, Eq(2827012235));
  EXPECT_THAT(streams[0].frames, SizeIs(1746));
  EXPECT_THAT(streams[1].ssrc, Eq(1651489786));
  EXPECT_THAT(streams[1].frames, SizeIs(1157));
  EXPECT_THAT(streams[2].ssrc, Eq(1934275846));
  EXPECT_THAT(streams[2].frames, SizeIs(361));
}

}  // namespace
}  // namespace webrtc::video_timing_simulator
