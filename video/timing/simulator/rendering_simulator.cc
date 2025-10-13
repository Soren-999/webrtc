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

#include <cstdint>
#include <memory>
#include <utility>

#include "absl/algorithm/container.h"
#include "absl/base/nullability.h"
#include "absl/container/flat_hash_map.h"
#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "api/video/encoded_frame.h"
#include "api/video/video_frame.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "rtc_base/logging.h"
#include "rtc_base/numerics/sequence_number_unwrapper.h"
#include "rtc_base/thread_annotations.h"
#include "video/timing/simulator/assembler.h"
#include "video/timing/simulator/rendering_tracker.h"
#include "video/timing/simulator/rtc_event_log_driver.h"
#include "video/timing/simulator/utils.h"

namespace webrtc::video_timing_simulator {

namespace {

// Observes the `RenderedTimingTracker` in order to collect frame metadata
// for the "dynamic" part of the simulation. The results in this part are
// explained by the timing components and are thus dependent on configuration
// and implementation.
class RenderedFrameCollector : public AssemblerEvents,
                               public RenderingTrackerEvents {
 public:
  explicit RenderedFrameCollector(Environment env, uint32_t ssrc);
  ~RenderedFrameCollector() = default;

  RenderedFrameCollector(const RenderedFrameCollector&) = delete;
  RenderedFrameCollector& operator=(const RenderedFrameCollector&) = delete;

  // Implements `AssemblerEvents` and `RenderedFrameEvents`.
  void OnAssembledFrame(const EncodedFrame& assembled_frame) override;
  void OnDecodedFrame(const EncodedFrame& decoded_frame,
                      int frames_dropped,
                      TimeDelta jitter_buffer_minimum_delay,
                      TimeDelta jitter_buffer_target_delay,
                      TimeDelta jitter_buffer_delay) override;
  void OnRenderedFrame(const VideoFrame& rendered_frame) override;

  // Outputs.
  RenderingSimulator::Stream GetStream() const;

 private:
  SequenceChecker sequence_checker_;
  Environment env_;
  const uint32_t ssrc_;

  SeqNumUnwrapper<uint16_t> rendered_frame_id_unwrapper_
      RTC_GUARDED_BY(sequence_checker_);
  absl::flat_hash_map</*frame_id*/ int64_t, RenderingSimulator::Frame>
      frame_metadatas_ RTC_GUARDED_BY(sequence_checker_);
};

class RenderingSimulatorStreamState
    : public RtcEventLogDriver::StreamStateInterface {
 public:
  RenderingSimulatorStreamState(const RenderingSimulator::Config& config,
                                Environment env,
                                uint32_t ssrc,
                                RenderingSimulator::Results* absl_nonnull
                                    results)
      : collector_(env, ssrc),
        tracker_(env,
                 RenderingTracker::Config{
                     .ssrc = ssrc,
                     .max_wait_for_keyframe = config.max_wait_for_keyframe,
                     .max_wait_for_frame = config.max_wait_for_frame,
                     .render_delay = config.render_delay},
                 config.video_timing_factory(env),
                 &collector_),
        assembler_(env, ssrc, &collector_, &tracker_),
        results_(*results) {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    tracker_.SetDecodedFrameIdCallback(&assembler_);
  }
  ~RenderingSimulatorStreamState() {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    results_.streams.push_back(collector_.GetStream());
  }

  // Implements `RtcEventLogDriver::StreamStateInterface`.
  void InsertPacket(const RtpPacketReceived& rtp_packet) override {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    assembler_.InsertPacket(rtp_packet);
  }

 private:
  SequenceChecker sequence_checker_;
  RenderedFrameCollector collector_ RTC_GUARDED_BY(sequence_checker_);
  RenderingTracker tracker_ RTC_GUARDED_BY(sequence_checker_);
  Assembler assembler_ RTC_GUARDED_BY(sequence_checker_);
  RenderingSimulator::Results& results_;
};

}  // namespace

RenderingSimulator::RenderingSimulator(Config config) : config_(config) {}

RenderingSimulator::Results RenderingSimulator::Simulate(
    const ParsedRtcEventLog& parsed_log) const {
  Results results;
  results.name = config_.name;

  auto stream_state_factory = [this, &results](Environment env, uint32_t ssrc) {
    return std::make_unique<RenderingSimulatorStreamState>(config_, env, ssrc,
                                                           &results);
  };

  {
    RtcEventLogDriver rtc_event_log_simulator(&parsed_log,
                                              config_.field_trials_string,
                                              std::move(stream_state_factory));
    rtc_event_log_simulator.Simulate();
  }

  absl::c_sort(results.streams);
  return results;
}

RenderedFrameCollector::RenderedFrameCollector(Environment env, uint32_t ssrc)
    : env_(env), ssrc_(ssrc) {}

void RenderedFrameCollector::OnAssembledFrame(
    const EncodedFrame& assembled_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  int64_t frame_id = assembled_frame.Id();
  if (frame_metadatas_.contains(frame_id)) {
    RTC_LOG(LS_WARNING) << "Assembled frame_id=" << frame_id
                        << " had already been collected";
    return;
  }
  auto& frame_metadata = frame_metadatas_[frame_id];
  frame_metadata.size = DataSize::Bytes(assembled_frame.size());
  frame_metadata.payload_type = assembled_frame.PayloadType();
  frame_metadata.rtp_timestamp = assembled_frame.RtpTimestamp();
  frame_metadata.ssrc = ssrc_;
  frame_metadata.frame_id = frame_id;
  frame_metadata.spatial_id = assembled_frame.SpatialIndex().value_or(-1);
  frame_metadata.temporal_id = assembled_frame.TemporalIndex().value_or(-1);
  frame_metadata.num_references = assembled_frame.num_references;
  FrameArrivalTimestamps frame_arrival =
      GetFrameArrivalTimestamps(assembled_frame);
  frame_metadata.first_packet_arrival = frame_arrival.first_packet;
  frame_metadata.last_packet_arrival = frame_arrival.last_packet;
  frame_metadata.assembled_timestamp = env_.clock().CurrentTime();
}

void RenderedFrameCollector::OnDecodedFrame(
    const EncodedFrame& decoded_frame,
    int frames_dropped,
    TimeDelta jitter_buffer_minimum_delay,
    TimeDelta jitter_buffer_target_delay,
    TimeDelta jitter_buffer_delay) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  int64_t frame_id = decoded_frame.Id();
  auto it = frame_metadatas_.find(frame_id);
  if (it == frame_metadatas_.end()) {
    RTC_LOG(LS_WARNING) << "Decoded frame_id=" << frame_id
                        << " had no assembly information collected";
    return;
  }
  auto& frame_metadata = it->second;
  frame_metadata.frame_id = frame_id;
  frame_metadata.decoded_timestamp = env_.clock().CurrentTime();
  frame_metadata.frames_dropped = frames_dropped;
  frame_metadata.jitter_buffer_minimum_delay = jitter_buffer_minimum_delay;
  frame_metadata.jitter_buffer_target_delay = jitter_buffer_target_delay;
  frame_metadata.jitter_buffer_delay = jitter_buffer_delay;
}

void RenderedFrameCollector::OnRenderedFrame(const VideoFrame& rendered_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  uint16_t frame_id = rendered_frame.id();
  int64_t unwrapped_frame_id = rendered_frame_id_unwrapper_.Unwrap(frame_id);
  auto it = frame_metadatas_.find(unwrapped_frame_id);
  if (it == frame_metadatas_.end()) {
    RTC_LOG(LS_WARNING) << "Rendered frame_id=" << unwrapped_frame_id
                        << " had no decode information collected";
    return;
  }
  auto& frame_metadata = it->second;
  frame_metadata.rendered_timestamp = env_.clock().CurrentTime();
}

RenderingSimulator::Stream RenderedFrameCollector::GetStream() const {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  RenderingSimulator::Stream stream;
  stream.ssrc = ssrc_;
  stream.frames.reserve(frame_metadatas_.size());
  for (const auto& [key, value] : frame_metadatas_) {
    stream.frames.push_back(value);
  }
  absl::c_sort(stream.frames);
  return stream;
}

}  // namespace webrtc::video_timing_simulator
