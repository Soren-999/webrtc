/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_tools/rtc_event_log_visualizer/analyze_video.h"

#include <optional>
#include <utility>
#include <vector>

#include "absl/algorithm/container.h"
#include "absl/base/nullability.h"
#include "absl/strings/str_cat.h"
#include "absl/strings/string_view.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "rtc_tools/rtc_event_log_visualizer/analyzer_common.h"
#include "rtc_tools/rtc_event_log_visualizer/plot_base.h"
#include "video/timing/simulator/decodability_simulator.h"
#include "video/timing/simulator/rendering_simulator.h"

namespace webrtc {

using video_timing_simulator::DecodabilitySimulator;
using video_timing_simulator::RenderingSimulator;

namespace {

// Accessors that are used to calculate fps.
constexpr std::optional<float> kOne = 1.0;

Timestamp AssembledTimestamp(const RenderingSimulator::Frame& frame) {
  return frame.assembled_timestamp;
}
std::optional<float> AssembledCount(const RenderingSimulator::Frame& frame) {
  return frame.assembled_timestamp.IsFinite() ? kOne : std::nullopt;
}

Timestamp DecodableTimestamp(const DecodabilitySimulator::Frame& frame) {
  return frame.decodable_timestamp;
}
std::optional<float> DecodableCount(const DecodabilitySimulator::Frame& frame) {
  return frame.decodable_timestamp.IsFinite() ? kOne : std::nullopt;
}

Timestamp DecodedTimestamp(const RenderingSimulator::Frame& frame) {
  return frame.decoded_timestamp;
}
std::optional<float> DecodedCount(const RenderingSimulator::Frame& frame) {
  return frame.decoded_timestamp.IsFinite() ? kOne : std::nullopt;
}

Timestamp RenderedTimestamp(const RenderingSimulator::Frame& frame) {
  return frame.rendered_timestamp;
}
std::optional<float> RenderedCount(const RenderingSimulator::Frame& frame) {
  return frame.rendered_timestamp.IsFinite() ? kOne : std::nullopt;
}

// Accessors that are used to calculate timings.
auto AssemblyDurationCallTimeSec(const AnalyzerConfig& config) {
  return [config](const RenderingSimulator::Frame& frame) {
    return config.GetCallTimeSec(AssembledTimestamp(frame));
  };
}
std::optional<float> AssemblyDurationMs(
    const RenderingSimulator::Frame& frame) {
  return frame.AssemblyDuration().IsFinite()
             ? std::optional<float>(frame.AssemblyDuration().ms<float>())
             : std::nullopt;
}

auto DecodedCallTimeSec(const AnalyzerConfig& config) {
  return [config](const RenderingSimulator::Frame& frame) {
    return config.GetCallTimeSec(DecodedTimestamp(frame));
  };
}
std::optional<float> MinimumDelayMs(const RenderingSimulator::Frame& frame) {
  return frame.jitter_buffer_minimum_delay.IsFinite()
             ? std::optional<float>(
                   frame.jitter_buffer_minimum_delay.ms<float>())
             : std::nullopt;
}
std::optional<float> JitterBufferDelayMs(
    const RenderingSimulator::Frame& frame) {
  return frame.jitter_buffer_minimum_delay.IsFinite()
             ? std::optional<float>(frame.jitter_buffer_delay.ms<float>())
             : std::nullopt;
}

// Accessors that are used to calculate decodable inters.
auto DecodableCallTimeSec(const AnalyzerConfig& config) {
  return [config](const DecodabilitySimulator::Frame& frame) {
    return config.GetCallTimeSec(DecodableTimestamp(frame));
  };
}

std::optional<float> InterFrameSizeBytes(
    const DecodabilitySimulator::Frame& prev,
    const DecodabilitySimulator::Frame& cur) {
  return cur.InterFrameSizeBytes(prev);
}

std::optional<float> InterDepartureTime(
    const DecodabilitySimulator::Frame& prev,
    const DecodabilitySimulator::Frame& cur) {
  TimeDelta inter_departure_time = cur.InterDepartureTime(prev);
  return inter_departure_time.IsFinite()
             ? std::optional<float>(inter_departure_time.ms<float>())
             : std::nullopt;
}

std::optional<float> InterArrivalTime(const DecodabilitySimulator::Frame& prev,
                                      const DecodabilitySimulator::Frame& cur) {
  TimeDelta inter_arrival_time = cur.InterArrivalTime(prev);
  return inter_arrival_time.IsFinite()
             ? std::optional<float>(inter_arrival_time.ms<float>())
             : std::nullopt;
}

// Figure helpers.
void SetPlotXAxis(const AnalyzerConfig& config, Plot* plot) {
  plot->SetXAxis(config.CallBeginTimeSec(), config.CallEndTimeSec(), "Time (s)",
                 kLeftMargin, kRightMargin);
}

void SetPlotSuggestedYAxis(float min_value,
                           float max_value,
                           absl::string_view label,
                           Plot* plot) {
  plot->SetSuggestedYAxis(min_value, max_value, std::string(label),
                          kBottomMargin, kTopMargin);
}

template <typename StreamT>
void SetPlotTitle(absl::string_view prefix,
                  const ParsedRtcEventLog& parsed_log,
                  const AnalyzerConfig& config,
                  const StreamT& stream,
                  Plot* plot) {
  plot->SetTitle(
      std::string(prefix) + " for " +
      GetStreamName(parsed_log, kIncomingPacket, stream.ssrc) + " created at " +
      absl::StrCat(config.GetCallTimeSec(stream.creation_timestamp)) + " s");
}

}  // namespace

LazyVideoTimingSimulatorResults::LazyVideoTimingSimulatorResults(
    const ParsedRtcEventLog* absl_nonnull parsed_log,
    absl::string_view field_trials_string)
    : parsed_log_(*parsed_log),
      field_trials_string_(field_trials_string),
      decodability_results_(std::nullopt),
      rendering_results_(std::nullopt) {}

video_timing_simulator::DecodabilitySimulator::Results&
LazyVideoTimingSimulatorResults::GetDecodabilityResults() {
  if (!decodability_results_.has_value()) {
    DecodabilitySimulator simulator;
    decodability_results_ = simulator.Simulate(parsed_log_);
  }
  return *decodability_results_;
}

video_timing_simulator::RenderingSimulator::Results&
LazyVideoTimingSimulatorResults::GetRenderingResults() {
  if (!rendering_results_.has_value()) {
    RenderingSimulator::Config config;
    config.field_trials_string = field_trials_string_;
    RenderingSimulator simulator(config);
    rendering_results_ = simulator.Simulate(parsed_log_);
  }

  return *rendering_results_;
}

void CreateVideoFrameSimulatorGraphs_Fps(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection) {
  const DecodabilitySimulator::Results& decodability_results =
      results.GetDecodabilityResults();
  const RenderingSimulator::Results& rendering_results =
      results.GetRenderingResults();

  AnalyzerConfig fps_window = config;
  fps_window.window_duration_ = TimeDelta::Seconds(10);
  fps_window.step_ = TimeDelta::Millis(200);

  for (const auto& rendered_stream : rendering_results.streams) {
    if (rendered_stream.IsEmpty()) {
      continue;
    }
    // Left join rendered and decodable.
    const DecodabilitySimulator::Stream* decodable_stream_ptr = nullptr;
    for (const auto& decodable_stream : decodability_results.streams) {
      if (decodable_stream.creation_timestamp ==
              rendered_stream.creation_timestamp &&
          decodable_stream.ssrc == rendered_stream.ssrc) {
        decodable_stream_ptr = &decodable_stream;
      }
    }

    // Copy so that we can re-sort.
    std::vector<RenderingSimulator::Frame> rendered_frames =
        rendered_stream.frames;

    Plot* plot = plot_collection.AppendNewPlot("simulated_video_fps");

    absl::c_sort(rendered_frames, [](const auto& a, const auto& b) {
      return a.assembled_timestamp < b.assembled_timestamp;
    });
    TimeSeries assembled_fps("assembled_fps", LineStyle::kLine);
    MovingAverage<RenderingSimulator::Frame, float>(
        AssembledCount, rendered_frames, fps_window, &assembled_fps,
        AssembledTimestamp);
    plot->AppendTimeSeries(std::move(assembled_fps));

    absl::c_sort(rendered_frames, [](const auto& a, const auto& b) {
      return a.decoded_timestamp < b.decoded_timestamp;
    });
    TimeSeries decoded_fps("decoded_fps", LineStyle::kLine);
    MovingAverage<RenderingSimulator::Frame, float>(
        DecodedCount, rendered_frames, fps_window, &decoded_fps,
        DecodedTimestamp);
    plot->AppendTimeSeries(std::move(decoded_fps));

    absl::c_sort(rendered_frames, [](const auto& a, const auto& b) {
      return a.rendered_timestamp < b.rendered_timestamp;
    });
    TimeSeries rendered_fps("rendered_fps", LineStyle::kLine);
    MovingAverage<RenderingSimulator::Frame, float>(
        RenderedCount, rendered_frames, fps_window, &rendered_fps,
        RenderedTimestamp);
    plot->AppendTimeSeries(std::move(rendered_fps));

    if (decodable_stream_ptr) {
      TimeSeries decodable_fps("decodable_fps", LineStyle::kLine);
      MovingAverage<DecodabilitySimulator::Frame, float>(
          DecodableCount, decodable_stream_ptr->frames, fps_window,
          &decodable_fps, DecodableTimestamp);
      plot->AppendTimeSeries(std::move(decodable_fps));
    }

    // Axes settings.
    SetPlotXAxis(config, plot);
    SetPlotSuggestedYAxis(0, 30, "Frame rates (fps)", plot);
    SetPlotTitle("Frame rates", parsed_log, config, rendered_stream, plot);
  }
}

void CreateVideoFrameSimulatorGraphs_Timings(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection) {
  for (const auto& rendered_stream : results.GetRenderingResults().streams) {
    if (rendered_stream.IsEmpty()) {
      continue;
    }

    // Copy so that we can re-sort.
    std::vector<RenderingSimulator::Frame> rendered_frames =
        rendered_stream.frames;

    Plot* plot = plot_collection.AppendNewPlot("simulated_video_timings");

    absl::c_sort(rendered_frames, [](const auto& a, const auto& b) {
      return a.assembled_timestamp < b.assembled_timestamp;
    });
    TimeSeries assembly_duration_ms("assembly_duration_ms", LineStyle::kBar,
                                    PointStyle::kHighlight);
    ProcessPoints<RenderingSimulator::Frame>(
        AssemblyDurationCallTimeSec(config), AssemblyDurationMs,
        rendered_frames, &assembly_duration_ms);
    plot->AppendTimeSeries(std::move(assembly_duration_ms));

    absl::c_sort(rendered_frames, [](const auto& a, const auto& b) {
      return a.decoded_timestamp < b.decoded_timestamp;
    });
    TimeSeries minimum_delay_ms("minimum_delay_ms", LineStyle::kLine);
    ProcessPoints<RenderingSimulator::Frame>(DecodedCallTimeSec(config),
                                             MinimumDelayMs, rendered_frames,
                                             &minimum_delay_ms);
    plot->AppendTimeSeries(std::move(minimum_delay_ms));

    TimeSeries jitter_buffer_delay_ms("jitter_buffer_delay_ms",
                                      LineStyle::kLine);
    ProcessPoints<RenderingSimulator::Frame>(
        DecodedCallTimeSec(config), JitterBufferDelayMs, rendered_frames,
        &jitter_buffer_delay_ms);
    plot->AppendTimeSeries(std::move(jitter_buffer_delay_ms));

    // Axes settings.
    SetPlotXAxis(config, plot);
    SetPlotSuggestedYAxis(0, 300, "Timings (ms)", plot);
    SetPlotTitle("Timings", parsed_log, config, rendered_stream, plot);
  }
}

void CreateVideoFrameSimulatorGraphs_DecodableSizeInters(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection) {
  for (const auto& decodable_stream :
       results.GetDecodabilityResults().streams) {
    if (decodable_stream.IsEmpty()) {
      continue;
    }

    Plot* plot =
        plot_collection.AppendNewPlot("simulated_video_decodable_size_inters");

    TimeSeries inter_frame_size_bytes("inter_frame_size_bytes", LineStyle::kBar,
                                      PointStyle::kHighlight);
    ProcessPairs<DecodabilitySimulator::Frame, float>(
        DecodableCallTimeSec(config), InterFrameSizeBytes,
        decodable_stream.frames, &inter_frame_size_bytes);
    plot->AppendTimeSeries(std::move(inter_frame_size_bytes));

    // Axes settings.
    SetPlotXAxis(config, plot);
    SetPlotSuggestedYAxis(-2000, 2000, "Sizes (bytes)", plot);
    SetPlotTitle("Decodable inter frame sizes", parsed_log, config,
                 decodable_stream, plot);
  }
}

void CreateVideoFrameSimulatorGraphs_DecodableDelayInters(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection) {
  for (const auto& decodable_stream :
       results.GetDecodabilityResults().streams) {
    if (decodable_stream.IsEmpty()) {
      continue;
    }

    Plot* plot =
        plot_collection.AppendNewPlot("simulated_video_decodable_delay_inters");

    TimeSeries inter_departure_time_ms("inter_departure_time_ms",
                                       LineStyle::kBar, PointStyle::kHighlight);
    ProcessPairs<DecodabilitySimulator::Frame, float>(
        DecodableCallTimeSec(config), InterDepartureTime,
        decodable_stream.frames, &inter_departure_time_ms);
    plot->AppendTimeSeries(std::move(inter_departure_time_ms));

    TimeSeries inter_arrival_time_ms("inter_arrival_time_ms", LineStyle::kBar,
                                     PointStyle::kHighlight);
    ProcessPairs<DecodabilitySimulator::Frame, float>(
        DecodableCallTimeSec(config), InterArrivalTime, decodable_stream.frames,
        &inter_arrival_time_ms);
    plot->AppendTimeSeries(std::move(inter_arrival_time_ms));

    // Axes settings.
    SetPlotXAxis(config, plot);
    SetPlotSuggestedYAxis(-100, 100, "Delays (ms)", plot);
    SetPlotTitle("Decodable inter frame delays", parsed_log, config,
                 decodable_stream, plot);
  }
}

}  // namespace webrtc
