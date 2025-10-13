/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <cstdio>
#include <string>

#include "absl/flags/flag.h"
#include "absl/flags/parse.h"
#include "absl/flags/usage.h"
#include "api/numerics/samples_stats_counter.h"
#include "api/rtc_error.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "video/timing/simulator/rendering_simulator.h"

ABSL_FLAG(std::string, input_log, "", "File path to input RtcEventLog");
ABSL_FLAG(std::string, force_fieldtrials, "", "Field trials");

namespace webrtc::video_timing_simulator {

RTCError RunRenderingSimulator() {
  std::string input_log_path = absl::GetFlag(FLAGS_input_log);
  if (input_log_path.empty()) {
    return RTCError(RTCErrorType::INVALID_PARAMETER, "File does not exist");
  }

  ParsedRtcEventLog parsed_log;
  ParsedRtcEventLog::ParseStatus parse_status =
      parsed_log.ParseFile(absl::GetFlag(FLAGS_input_log));
  if (!parse_status.ok()) {
    return RTCError(RTCErrorType::INTERNAL_ERROR, parse_status.message());
  }

  RenderingSimulator simulator(
      {.name = "video_timing_simulator",
       .field_trials_string = absl::GetFlag(FLAGS_force_fieldtrials)});
  RenderingSimulator::Results results = simulator.Simulate(parsed_log);

  // TODO(brandtr): Move this into `Results`.
  for (const auto& stream : results.streams) {
    SamplesStatsCounter jitter_buffer_delay_stats;
    for (const auto& frame : stream.frames) {
      jitter_buffer_delay_stats.AddSample(
          {.value = frame.jitter_buffer_delay.ms<double>(),
           .time = frame.decoded_timestamp});
    }
    printf("jbd_ms(ssrc=%d): %d, %d, %d\n", static_cast<int>(stream.ssrc),
           static_cast<int>(jitter_buffer_delay_stats.GetMin()),
           static_cast<int>(jitter_buffer_delay_stats.GetAverage()),
           static_cast<int>(jitter_buffer_delay_stats.GetMax()));
  }

  return RTCError::OK();
}

// void run()
// - printf stats

}  // namespace webrtc::video_timing_simulator

int main(int argc, char* argv[]) {
  absl::SetProgramUsageMessage(
      "This program invokes the RenderingSimulator on an RtcEventLog and "
      "prints out stats. "
      "Example usage:\n"
      "video_timing_simulator --input_log=<logfile>\n");
  absl::ParseCommandLine(argc, argv);
  webrtc::RTCError error =
      webrtc::video_timing_simulator::RunRenderingSimulator();
  if (!error.ok()) {
    printf("Error: %s\n", error.message());
  }
  return 0;
}
