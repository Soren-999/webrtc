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
#include <string>
#include <utility>

#include "absl/base/nullability.h"
#include "absl/strings/string_view.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "rtc_tools/rtc_event_log_visualizer/analyzer_common.h"
#include "rtc_tools/rtc_event_log_visualizer/plot_base.h"
#include "video/timing/simulator/decodability_simulator.h"
#include "video/timing/simulator/frame_base.h"
#include "video/timing/simulator/rendering_simulator.h"

namespace webrtc {

using video_timing_simulator::DecodabilitySimulator;
using video_timing_simulator::RenderingSimulator;

namespace {

constexpr std::optional<float> kOne = 1.0;

// FPS helpers.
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

// Frame timing helpers.
auto DecodableCallTimeSec(const AnalyzerConfig& config) {
  return [&config](const DecodabilitySimulator::Frame& frame) {
    return config.GetCallTimeSec(DecodableTimestamp(frame));
  };
}
std::optional<float> DecodableFrameDelayVariationMs(
    const DecodabilitySimulator::Frame& frame) {
  return frame.frame_delay_variation.IsFinite()
             ? std::optional<float>(
                   frame.frame_delay_variation.template ms<float>())
             : std::optional<float>();
}

auto RenderedCallTimeSec(const AnalyzerConfig& config) {
  return [&config](const RenderingSimulator::Frame& frame) {
    return config.GetCallTimeSec(RenderedTimestamp(frame));
  };
}
std::optional<float> RenderedFrameDelayVariationMs(
    const RenderingSimulator::Frame& frame) {
  return frame.frame_delay_variation.IsFinite()
             ? std::optional<float>(
                   frame.frame_delay_variation.template ms<float>())
             : std::optional<float>();
}

// Jitter buffer duration helpers.
std::optional<float> PacketBufferDurationMs(
    const RenderingSimulator::Frame& frame) {
  return frame.PacketBufferDuration().IsFinite()
             ? std::optional<float>(frame.PacketBufferDuration().ms<float>())
             : std::nullopt;
}
std::optional<float> JitterBufferMinimumDelayMs(
    const RenderingSimulator::Frame& frame) {
  return frame.jitter_buffer_minimum_delay.IsFinite()
             ? std::optional<float>(
                   frame.jitter_buffer_minimum_delay.ms<float>())
             : std::nullopt;
}
std::optional<float> FrameBufferDuration(
    const RenderingSimulator::Frame& frame) {
  return frame.FrameBufferDuration().IsFinite()
             ? std::optional<float>(frame.FrameBufferDuration().ms<float>())
             : std::nullopt;
}
std::optional<float> RenderMarginMs(const RenderingSimulator::Frame& frame) {
  return frame.RenderMargin().IsFinite()
             ? std::optional<float>(frame.RenderMargin().ms<float>())
             : std::nullopt;
}

// Figure helpers.
void SetPlotXAxis(Plot* plot,
                  const AnalyzerConfig& config,
                  const std::string& x_label) {
  plot->SetXAxis(config.CallBeginTimeSec(), config.CallEndTimeSec(), x_label,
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
                  const StreamT& stream) {
  plot->SetTitle(std::string(prefix) + " for " +
                 GetStreamName(parsed_log, kIncomingPacket, stream.ssrc));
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
    DecodabilitySimulator::Config config{.reuse_streams = true};
    DecodabilitySimulator simulator(config);
    decodability_results_ = simulator.Simulate(parsed_log_);
  }
  return *decodability_results_;
}

video_timing_simulator::RenderingSimulator::Results
LazyVideoTimingSimulatorResults::GetRenderingResults() {
  if (!rendering_results_.has_value()) {
    RenderingSimulator::Config config{
        .field_trials_string = field_trials_string_, .reuse_streams = true};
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
  DecodabilitySimulator::Results decodability_results =
      results.GetDecodabilityResults();
  RenderingSimulator::Results rendering_results = results.GetRenderingResults();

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

    // TODO(brandtr): Fix this.
    AnalyzerConfig fps_window = config;
    fps_window.window_duration_ = TimeDelta::Seconds(2);
    // fps_window.begin_time_ =
    // rendered_stream.frames.begin()->assembled_timestamp; fps_window.end_time_
    // = rendered_stream.frames.rbegin()->assembled_timestamp;
    fps_window.step_ = TimeDelta::Millis(300);

    Plot* plot = plot_collection.AppendNewPlot("simulated_video_fps");

    if (decodable_stream_ptr) {
      SortByDecodableOrder(decodable_stream_ptr->frames);
      TimeSeries decodable_afps("Decodable aFPS", LineStyle::kLine);
      MovingAverage<DecodabilitySimulator::Frame, float>(
          DecodableCount, decodable_stream_ptr->frames, fps_window,
          &decodable_afps, DecodableTimestamp);
      plot->AppendTimeSeries(std::move(decodable_afps));
    }

    SortByAssembledOrder(rendered_stream.frames);
    TimeSeries assembled_afps("Assembled aFPS", LineStyle::kLine);
    MovingAverage<RenderingSimulator::Frame, float>(
        AssembledCount, rendered_stream.frames, fps_window, &assembled_afps,
        AssembledTimestamp);
    plot->AppendTimeSeries(std::move(assembled_afps));

    SortByDecodedOrder(rendered_stream.frames);
    TimeSeries decoded_afps("Decoded aFPS", LineStyle::kLine);
    MovingAverage<RenderingSimulator::Frame, float>(
        DecodedCount, rendered_stream.frames, fps_window, &decoded_afps,
        DecodedTimestamp);
    plot->AppendTimeSeries(std::move(decoded_afps));

    SortByRenderedOrder(rendered_stream.frames);
    TimeSeries rendered_afps("Rendered aFPS", LineStyle::kLine);
    MovingAverage<RenderingSimulator::Frame, float>(
        RenderedCount, rendered_stream.frames, fps_window, &rendered_afps,
        RenderedTimestamp);
    plot->AppendTimeSeries(std::move(rendered_afps));

    SortByRenderedOrder(rendered_stream.frames);
    TimeSeries rendered_hfps("Rendered hFPS", LineStyle::kLine);
    float sum_irt_s = 0.0;
    float sum_irtsq_s2 = 0.0;
    ProcessPairs<RenderingSimulator::Frame, float>(
        [&](const auto& a) {
          return config.GetCallTimeSec(a.rendered_timestamp);
        },
        [&sum_irt_s, &sum_irtsq_s2](const auto& prev, const auto& cur) {
          TimeDelta irt = InterRenderedTime(cur, prev);
          if (!irt.IsFinite()) {
            return std::optional<float>();
          }
          float irt_s = irt.seconds<float>();
          sum_irt_s += irt_s;
          sum_irtsq_s2 += irt_s * irt_s;
          if (sum_irt_s <= 0.0) {
            return std::optional<float>();
          }
          return std::optional<float>(sum_irt_s / sum_irtsq_s2);
        },
        rendered_stream.frames, &rendered_hfps);
    plot->AppendTimeSeries(std::move(rendered_hfps));

    // Axes settings.
    SetPlotXAxis(plot, config, "Call time (s)");
    SetPlotSuggestedYAxis(plot, 0, 30, "Frame rates (fps)");
    SetPlotTitle(plot, "Average frame rates", parsed_log, rendered_stream);
  }
}

void CreateVideoFrameSimulatorGraphs_DecodableFrameTimings(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection) {
  DecodabilitySimulator::Results decodability_results =
      results.GetDecodabilityResults();

  for (auto& stream : decodability_results.streams) {
    if (stream.IsEmpty()) {
      continue;
    }

    Plot* plot = plot_collection.AppendNewPlot(
        "simulated_video_decodable_frame_timings");

    SortByDepartureOrder(stream.frames);
    TimeSeries inter_departure_time_ms(
        "inter_departure_time_ms (RTP timestamp)", LineStyle::kBar,
        PointStyle::kHighlight);
    ProcessPairs<DecodabilitySimulator::Frame, float>(
        [&](const auto& a) {
          return config.GetCallTimeSec(a.ArrivalTimestamp());
        },
        [](const auto& prev, const auto& cur) {
          TimeDelta idt = InterDepartureTime(cur, prev);
          return idt.IsFinite() ? std::optional<float>(idt.ms<float>())
                                : std::optional<float>();
        },
        stream.frames, &inter_departure_time_ms);
    plot->AppendTimeSeries(std::move(inter_departure_time_ms));

    SortByArrivalOrder(stream.frames);
    TimeSeries inter_arrival_time_ms("inter_arrival_time_ms (decodable)",
                                     LineStyle::kBar, PointStyle::kHighlight);
    ProcessPairs<DecodabilitySimulator::Frame, float>(
        [&](const auto& a) {
          return config.GetCallTimeSec(a.ArrivalTimestamp());
        },
        [](const auto& prev, const auto& cur) {
          TimeDelta iat = InterDecodableTime(cur, prev);
          return iat.IsFinite() ? std::optional<float>(iat.ms<float>())
                                : std::optional<float>();
        },
        stream.frames, &inter_arrival_time_ms);
    plot->AppendTimeSeries(std::move(inter_arrival_time_ms));

    SortByArrivalOrder(stream.frames);
    stream.PopulateFrameDelayVariations(0.0, 3000);
    TimeSeries frame_delay_variation_ms(
        "frame_delay_variation_ms (RTP timestamp->decodable)",
        LineStyle::kLine);
    ProcessPoints<DecodabilitySimulator::Frame>(
        DecodableCallTimeSec(config), DecodableFrameDelayVariationMs,
        stream.frames, &frame_delay_variation_ms);
    plot->AppendTimeSeries(std::move(frame_delay_variation_ms));

    SetPlotXAxis(plot, config, "Decodable time (s)");
    SetPlotSuggestedYAxis(plot, 0, 100, "Timings (ms)");
    SetPlotTitle(plot, "Per-frame decodable timings", parsed_log, stream);
  }
}

void CreateVideoFrameSimulatorGraphs_RenderedFrameTimings(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection) {
  RenderingSimulator::Results rendering_results = results.GetRenderingResults();

  for (auto& stream : rendering_results.streams) {
    if (stream.IsEmpty()) {
      continue;
    }

    Plot* plot =
        plot_collection.AppendNewPlot("simulated_video_rendered_frame_timings");

    SortByAssembledOrder(stream.frames);
    TimeSeries inter_assembled_time_ms("inter_assembled_time_ms",
                                       LineStyle::kBar, PointStyle::kHighlight);
    ProcessPairs<RenderingSimulator::Frame, float>(
        [&](const auto& a) {
          return config.GetCallTimeSec(a.ArrivalTimestamp());
        },
        [](const auto& prev, const auto& cur) {
          TimeDelta iat = InterAssembledTime(cur, prev);
          return iat.IsFinite() ? std::optional<float>(iat.ms<float>())
                                : std::optional<float>();
        },
        stream.frames, &inter_assembled_time_ms);
    plot->AppendTimeSeries(std::move(inter_assembled_time_ms));

    SortByRenderedOrder(stream.frames);
    TimeSeries inter_rendered_time_ms("inter_rendered_time_ms", LineStyle::kBar,
                                      PointStyle::kHighlight);
    ProcessPairs<RenderingSimulator::Frame, float>(
        [&](const auto& a) {
          return config.GetCallTimeSec(a.ArrivalTimestamp());
        },
        [](const auto& prev, const auto& cur) {
          TimeDelta irt = InterRenderedTime(cur, prev);
          return irt.IsFinite() ? std::optional<float>(irt.ms<float>())
                                : std::optional<float>();
        },
        stream.frames, &inter_rendered_time_ms);
    plot->AppendTimeSeries(std::move(inter_rendered_time_ms));

    SortByRenderedOrder(stream.frames);
    stream.PopulateFrameDelayVariations(0.0, 3000);
    TimeSeries frame_delay_variation_ms(
        "frame_delay_variation_ms (RTP timestamp->rendered)", LineStyle::kLine);
    ProcessPoints<RenderingSimulator::Frame>(
        RenderedCallTimeSec(config), RenderedFrameDelayVariationMs,
        stream.frames, &frame_delay_variation_ms);
    plot->AppendTimeSeries(std::move(frame_delay_variation_ms));

    SetPlotXAxis(plot, config, "Rendered time (s)");
    SetPlotSuggestedYAxis(plot, -100, 100, "Timings (ms)");
    SetPlotTitle(plot, "Per-frame rendered timings", parsed_log, stream);
  }
}

void CreateVideoFrameSimulatorGraphs_JitterBufferDurations(
    const ParsedRtcEventLog& parsed_log,
    const AnalyzerConfig& config,
    LazyVideoTimingSimulatorResults& results,
    PlotCollection& plot_collection) {
  RenderingSimulator::Results rendering_results = results.GetRenderingResults();
  for (auto& rendered_stream : rendering_results.streams) {
    if (rendered_stream.IsEmpty()) {
      continue;
    }
    Plot* plot = plot_collection.AppendNewPlot(
        "simulated_video_jitter_buffer_durations");

    TimeSeries packet_buffer_duration_ms(
        "PacketBuffer duration (ms)", LineStyle::kBar, PointStyle::kHighlight);
    ProcessPoints<RenderingSimulator::Frame>(
        RenderedCallTimeSec(config), PacketBufferDurationMs,
        rendered_stream.frames, &packet_buffer_duration_ms);
    plot->AppendTimeSeries(std::move(packet_buffer_duration_ms));

    TimeSeries jitter_buffer_minimum_delay_ms(
        "jitterBufferMinimumDelay (ms; RTCStats)", LineStyle::kLine);
    ProcessPoints<RenderingSimulator::Frame>(
        RenderedCallTimeSec(config), JitterBufferMinimumDelayMs,
        rendered_stream.frames, &jitter_buffer_minimum_delay_ms);
    plot->AppendTimeSeries(std::move(jitter_buffer_minimum_delay_ms));

    TimeSeries frame_buffer_duration_ms(
        "FrameBuffer duration (ms)", LineStyle::kBar, PointStyle::kHighlight);
    ProcessPoints<RenderingSimulator::Frame>(
        RenderedCallTimeSec(config), FrameBufferDuration,
        rendered_stream.frames, &frame_buffer_duration_ms);
    plot->AppendTimeSeries(std::move(frame_buffer_duration_ms));

    // TODO(brandtr): Undecodable duration?

    TimeSeries render_margin_ms("Render margin (ms)", LineStyle::kBar,
                                PointStyle::kHighlight);
    ProcessPoints<RenderingSimulator::Frame>(
        RenderedCallTimeSec(config), RenderMarginMs, rendered_stream.frames,
        &render_margin_ms);
    plot->AppendTimeSeries(std::move(render_margin_ms));

    // Axes settings.
    SetPlotXAxis(plot, config, "Rendered timestamp (s)");
    SetPlotSuggestedYAxis(plot, 0, 300, "Durations (ms)");
    SetPlotTitle(plot, "Per-frame jitter buffer durations", parsed_log,
                 rendered_stream);
  }
}

}  // namespace webrtc
