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

#include <memory>

#include "api/test/create_time_controller.h"
#include "api/test/time_controller.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "test/create_test_environment.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

TEST(FrameSimulatorTest, Init) {
  std::unique_ptr<TimeController> time_controller =
      CreateSimulatedTimeController();
  Environment env = CreateTestEnvironment(CreateTestEnvironmentOptions{
      .field_trials = "WebRTC-Todo/Enabled/", .time = time_controller.get()});

  printf("Parsing\n");
  ParsedRtcEventLog parsed_log;
  parsed_log.ParseFile(
      "/usr/local/google/home/brandtr/tmp/"
      "webrtc_event_log_01_A59B73827B8379026C49762808C0904F.log");

  auto video_timing =
      std::make_unique<VCMTiming>(&env.clock(), env.field_trials());

  FrameSimulatorRun simulator(env, *time_controller, parsed_log,
                              std::move(video_timing));
  printf("Starting simulation\n");
  auto ret = simulator.Simulate();
}

}  // namespace
}  // namespace webrtc
