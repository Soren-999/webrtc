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

#include "absl/base/nullability.h"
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

// Accessors that are used to calculate durations.
auto PacketBufferDurationCallTimeSec(const AnalyzerConfig& config) {
  return [&config](const RenderingSimulator::Frame& frame) {
    return config.GetCallTimeSec(AssembledTimestamp(frame));
  };
}
std::optional<float> PacketBufferDurationMs(
    const RenderingSimulator::Frame& frame) {
  return frame.PacketBufferDuration().IsFinite()
             ? std::optional<float>(frame.PacketBufferDuration().ms<float>())
             : std::nullopt;
}

auto DecodedCallTimeSec(const AnalyzerConfig& config) {
  return [&config](const RenderingSimulator::Frame& frame) {
    return config.GetCallTimeSec(DecodedTimestamp(frame));
  };
}
std::optional<float> FrameBufferDuration(
    const RenderingSimulator::Frame& frame) {
  return frame.FrameBufferDuration().IsFinite()
             ? std::optional<float>(frame.FrameBufferDuration().ms<float>())
             : std::nullopt;
}
std::optional<float> JitterBufferMinimumDelayMs(
    const RenderingSimulator::Frame& frame) {
  return frame.jitter_buffer_minimum_delay.IsFinite()
             ? std::optional<float>(
                   frame.jitter_buffer_minimum_delay.ms<float>())
             : std::nullopt;
}
std::optional<float> RenderMarginMs(const RenderingSimulator::Frame& frame) {
  return frame.RenderMargin().IsFinite()
             ? std::optional<float>(frame.RenderMargin().ms<float>())
             : std::nullopt;
}

// Figure helpers.
void SetPlotXAxis(Plot* plot, const AnalyzerConfig& config) {
  plot->SetXAxis(config.CallBeginTimeSec(), config.CallEndTimeSec(), "Time (s)",
                 kLeftMargin, kRightMargin);
}

void SetPlotSuggestedYAxis(Plot* plot,
                           float min_value,
                           float max_value,
                           absl::string_view label) {
  plot->SetSuggestedYAxis(min_value, max_value, std::string(label),
                          kBottomMargin, kTopMargin);
}

template <typename StreamT>
void SetPlotTitle(Plot* plot,
                  absl::string_view prefix,
                  const ParsedRtcEventLog& parsed_log,
                  const AnalyzerConfig& config,
                  const StreamT& stream) {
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

video_timing_simulator::DecodabilitySimulator::Results
LazyVideoTimingSimulatorResults::GetDecodabilityResults() {
  if (!decodability_results_.has_value()) {
    DecodabilitySimulator simulator;
    decodability_results_ = simulator.Simulate(parsed_log_);
  }
  return *decodability_results_;
}

video_timing_simulator::RenderingSimulator::Results
LazyVideoTimingSimulatorResults::GetRenderingResults() {
  if (!rendering_results_.has_value()) {
    RenderingSimulator::Config config{.field_trials_string =
                                          field_trials_string_};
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
  // Copy so that we can re-sort.
  DecodabilitySimulator::Results decodability_results =
      results.GetDecodabilityResults();
  RenderingSimulator::Results rendering_results = results.GetRenderingResults();

  AnalyzerConfig fps_window = config;
  fps_window.window_duration_ = TimeDelta::Seconds(10);
  fps_window.step_ = TimeDelta::Millis(300);

  for (auto& rendered_stream : rendering_results.streams) {
    if (rendered_stream.IsEmpty()) {
      continue;
    }
    // Left join rendered and decodable.
    DecodabilitySimulator::Stream* decodable_stream_ptr = nullptr;
    for (auto& decodable_stream : decodability_results.streams) {
      if (decodable_stream.creation_timestamp ==
              rendered_stream.creation_timestamp &&
          decodable_stream.ssrc == rendered_stream.ssrc) {
        decodable_stream_ptr = &decodable_stream;
      }
    }

    Plot* plot = plot_collection.AppendNewPlot("simulated_video_fps");

    SortFramesInAssembledOrder(rendered_stream.frames);
    TimeSeries assembled_fps("Assembled FPS", LineStyle::kLine);
    MovingAverage<RenderingSimulator::Frame, float>(
        AssembledCount, rendered_stream.frames, fps_window, &assembled_fps,
        AssembledTimestamp);
    plot->AppendTimeSeries(std::move(assembled_fps));

    SortFramesInDecodedOrder(rendered_stream.frames);
    TimeSeries decoded_fps("Decoded FPS", LineStyle::kLine);
    MovingAverage<RenderingSimulator::Frame, float>(
        DecodedCount, rendered_stream.frames, fps_window, &decoded_fps,
        DecodedTimestamp);
    plot->AppendTimeSeries(std::move(decoded_fps));

    SortFramesInRenderedOrder(rendered_stream.frames);
    TimeSeries rendered_fps("Rendered FPS", LineStyle::kLine);
    MovingAverage<RenderingSimulator::Frame, float>(
        RenderedCount, rendered_stream.frames, fps_window, &rendered_fps,
        RenderedTimestamp);
    plot->AppendTimeSeries(std::move(rendered_fps));

    if (decodable_stream_ptr) {
      SortFramesInDecodableOrder(decodable_stream_ptr->frames);
      TimeSeries decodable_fps("Decodable FPS", LineStyle::kLine);
      MovingAverage<DecodabilitySimulator::Frame, float>(
          DecodableCount, decodable_stream_ptr->frames, fps_window,
          &decodable_fps, DecodableTimestamp);
      plot->AppendTimeSeries(std::move(decodable_fps));
    }

    // Axes settings.
    SetPlotXAxis(plot, config);
    SetPlotSuggestedYAxis(plot, 0, 30, "Frame rates (fps)");
    SetPlotTitle(plot, "Average frame rates", parsed_log, config,
                 rendered_stream);
  }
}

void CreateVideoFrameSimulatorGraphs_FrameTimings(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection) {
  // Copy so that we can re-sort.
  RenderingSimulator::Results rendering_results = results.GetRenderingResults();

  for (auto& rendered_stream : rendering_results.streams) {
    if (rendered_stream.IsEmpty()) {
      continue;
    }

    Plot* plot = plot_collection.AppendNewPlot("simulated_video_frame_timings");

    SortFramesInArrivalOrder(rendered_stream.frames);
    PopulateFrameDelayVariations(rendered_stream.frames);

    TimeSeries inter_departure_time_ms("inter_departure_time_ms (capture)",
                                       LineStyle::kBar, PointStyle::kHighlight);
    ProcessPairs<RenderingSimulator::Frame, float>(
        [&](const auto& a) {
          return config.GetCallTimeSec(a.ArrivalTimestamp());
        },
        [](const auto& prev, const auto& cur) {
          auto idt = InterDepartureTime(cur, prev);
          if (!idt.IsFinite() || std::abs(idt.ms()) > 10000) {
            return std::optional<float>();
          }
          return std::optional<float>(idt.template ms<float>());
        },
        rendered_stream.frames, &inter_departure_time_ms);
    plot->AppendTimeSeries(std::move(inter_departure_time_ms));

    TimeSeries inter_arrival_time_ms("inter_arrival_time_ms (render)",
                                     LineStyle::kBar, PointStyle::kHighlight);
    ProcessPairs<RenderingSimulator::Frame, float>(
        [&](const auto& a) {
          return config.GetCallTimeSec(a.ArrivalTimestamp());
        },
        [](const auto& prev, const auto& cur) {
          auto idt = InterArrivalTime(cur, prev);
          if (!idt.IsFinite() || std::abs(idt.ms()) > 10000) {
            return std::optional<float>();
          }
          return std::optional<float>(idt.template ms<float>());
        },
        rendered_stream.frames, &inter_arrival_time_ms);
    plot->AppendTimeSeries(std::move(inter_arrival_time_ms));

    TimeSeries frame_delay_variation_ms("frame_delay_variation_ms (render)",
                                        LineStyle::kLine);
    ProcessPoints<RenderingSimulator::Frame,
                  std::vector<RenderingSimulator::Frame>>(
        [&](const auto& a) {
          return config.GetCallTimeSec(a.ArrivalTimestamp());
        },
        [](const auto& a) {
          auto fdv = a.frame_delay_variation;
          if (!fdv.IsFinite() || std::abs(fdv.ms()) > 10000) {
            return std::optional<float>();
          }
          return std::optional<float>(fdv.template ms<float>());
        },
        rendered_stream.frames, &frame_delay_variation_ms);
    plot->AppendTimeSeries(std::move(frame_delay_variation_ms));

    TimeSeries inter_frame_delay_variation_ms(
        "inter_frame_delay_variation_ms (render)", LineStyle::kLine);
    ProcessPairs<RenderingSimulator::Frame, float>(
        [&](const auto& a) {
          return config.GetCallTimeSec(a.ArrivalTimestamp());
        },
        [](const auto& prev, const auto& cur) {
          auto ifdv = InterFrameDelayVariation(cur, prev);
          if (!ifdv.IsFinite() || std::abs(ifdv.ms()) > 10000) {
            return std::optional<float>();
          }
          return std::optional<float>(ifdv.template ms<float>());
        },
        rendered_stream.frames, &inter_frame_delay_variation_ms);
    plot->AppendTimeSeries(std::move(inter_frame_delay_variation_ms));

    // Axes settings.
    SetPlotXAxis(plot, config);
    SetPlotSuggestedYAxis(plot, 0, 500, "Timings (ms)");
    SetPlotTitle(plot, "Per-frame timings", parsed_log, config,
                 rendered_stream);
  }
}

void CreateVideoFrameSimulatorGraphs_JitterBufferDurations(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection) {
  // Copy so that we can re-sort.
  RenderingSimulator::Results rendering_results = results.GetRenderingResults();
  for (auto& rendered_stream : rendering_results.streams) {
    if (rendered_stream.IsEmpty()) {
      continue;
    }
    Plot* plot = plot_collection.AppendNewPlot(
        "simulated_video_jitter_buffer_durations");

    SortFramesInDecodedOrder(rendered_stream.frames);
    TimeSeries packet_buffer_duration_ms(
        "PacketBuffer duration (ms)", LineStyle::kBar, PointStyle::kHighlight);
    ProcessPoints<RenderingSimulator::Frame>(
        PacketBufferDurationCallTimeSec(config), PacketBufferDurationMs,
        rendered_stream.frames, &packet_buffer_duration_ms);
    plot->AppendTimeSeries(std::move(packet_buffer_duration_ms));

    SortFramesInDecodedOrder(rendered_stream.frames);
    TimeSeries jitter_buffer_minimum_delay_ms(
        "jitterBufferMinimumDelay (ms; RTCStats)", LineStyle::kLine);
    ProcessPoints<RenderingSimulator::Frame>(
        DecodedCallTimeSec(config), JitterBufferMinimumDelayMs,
        rendered_stream.frames, &jitter_buffer_minimum_delay_ms);
    plot->AppendTimeSeries(std::move(jitter_buffer_minimum_delay_ms));

    TimeSeries frame_buffer_duration_ms("FrameBuffer duration (ms)",
                                        LineStyle::kLine);
    ProcessPoints<RenderingSimulator::Frame>(
        DecodedCallTimeSec(config), FrameBufferDuration, rendered_stream.frames,
        &frame_buffer_duration_ms);
    plot->AppendTimeSeries(std::move(frame_buffer_duration_ms));

    TimeSeries render_margin_ms("Render margin (ms)", LineStyle::kLine);
    ProcessPoints<RenderingSimulator::Frame>(
        DecodedCallTimeSec(config), RenderMarginMs, rendered_stream.frames,
        &render_margin_ms);
    plot->AppendTimeSeries(std::move(render_margin_ms));

    // Axes settings.
    SetPlotXAxis(plot, config);
    SetPlotSuggestedYAxis(plot, 0, 300, "Durations (ms)");
    SetPlotTitle(plot, "Per-frame jitter buffer durations", parsed_log, config,
                 rendered_stream);
  }
}

}  // namespace webrtc
