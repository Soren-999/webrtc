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

#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "test/gtest.h"

namespace webrtc::video_frame_simulator {
namespace {

TEST(DecodabilitySimulatorTest, Happy) {
  ParsedRtcEventLog parsed_log;
  parsed_log.ParseFile(
      "/usr/local/google/home/brandtr/data/b443958469_video_behind_audio/"
      "Nofollow_webrtc_event_log_01_A59B73827B8379026C49762808C0904F.log");

  DecodabilitySimulator simulator(
      DecodabilitySimulator::Config{.name = "happy"});
  DecodabilitySimulator::Results results = simulator.Simulate(parsed_log);

  EXPECT_EQ(results.name, "happy");
  ASSERT_FALSE(results.streams.empty());
  EXPECT_EQ(results.streams[0].ssrc, 1343694140u);
  ASSERT_FALSE(results.streams[0].frames.empty());
  EXPECT_EQ(results.streams[0].frames[0].frame_id, 0);
}

}  // namespace
}  // namespace webrtc::video_frame_simulator
