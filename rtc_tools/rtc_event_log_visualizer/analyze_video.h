/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef RTC_TOOLS_RTC_EVENT_LOG_VISUALIZER_ANALYZE_VIDEO_H_
#define RTC_TOOLS_RTC_EVENT_LOG_VISUALIZER_ANALYZE_VIDEO_H_

#include <optional>
#include <string>

#include "absl/base/nullability.h"
#include "absl/strings/string_view.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "rtc_tools/rtc_event_log_visualizer/analyzer_common.h"
#include "rtc_tools/rtc_event_log_visualizer/plot_base.h"
#include "video/timing/simulator/decodability_simulator.h"
#include "video/timing/simulator/rendering_simulator.h"

namespace webrtc {

// Performs the simulations at most once.
class LazyVideoTimingSimulatorResults {
 public:
  LazyVideoTimingSimulatorResults(const ParsedRtcEventLog* absl_nonnull
                                      parsed_log,
                                  absl::string_view field_trials_string);

  video_timing_simulator::DecodabilitySimulator::Results&
  GetDecodabilityResults();
  video_timing_simulator::RenderingSimulator::Results& GetRenderingResults();

 private:
  const ParsedRtcEventLog& parsed_log_;
  const std::string field_trials_string_;

  std::optional<video_timing_simulator::DecodabilitySimulator::Results>
      decodability_results_;
  std::optional<video_timing_simulator::RenderingSimulator::Results>
      rendering_results_;

  video_timing_simulator::RenderingSimulator::Results
      rendering_results_assembled_order_;
  video_timing_simulator::RenderingSimulator::Results
      rendering_results_decoded_order_;
  video_timing_simulator::RenderingSimulator::Results
      rendering_results_rendered_order_;
};

void CreateVideoFrameSimulatorGraphs_Fps(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection);

void CreateVideoFrameSimulatorGraphs_Timings(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection);

void CreateVideoFrameSimulatorGraphs_DecodableSizeInters(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection);

void CreateVideoFrameSimulatorGraphs_DecodableDelayInters(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection);

}  // namespace webrtc

#endif  // RTC_TOOLS_RTC_EVENT_LOG_VISUALIZER_ANALYZE_VIDEO_H_
