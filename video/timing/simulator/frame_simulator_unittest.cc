/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/frame_simulator.h"

#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

TEST(FrameSimulatorTest, Happy) {
  ParsedRtcEventLog parsed_log;
  parsed_log.ParseFile(
      "/usr/local/google/home/brandtr/tmp/"
      "webrtc_event_log_01_A59B73827B8379026C49762808C0904F.log");

  FrameSimulator simulator(&parsed_log);
  FrameSimulatorRun::Config config;
  std::vector<FrameSimulatorRun::Config> configs = {config};
  auto ret = simulator.Simulate(configs);
}

}  // namespace
}  // namespace webrtc
