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

#include <cstdint>
#include <memory>
#include <utility>

#include "absl/algorithm/container.h"
#include "absl/base/nullability.h"
#include "absl/container/flat_hash_map.h"
#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/units/timestamp.h"
#include "api/video/encoded_frame.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "rtc_base/logging.h"
#include "rtc_base/thread_annotations.h"
#include "video/timing/simulator/assembler.h"
#include "video/timing/simulator/decodability_tracker.h"
#include "video/timing/simulator/rtc_event_log_driver.h"
#include "video/timing/simulator/utils.h"

namespace webrtc::video_frame_simulator {

namespace {

// Observes the `Assembler` and `DecodabilityTracker` in order to collect
// frame metadata for the "static" part of the simulation. This part is supposed
// to be fully explainable by the log itself and should NOT depend on any
// timing components.
class DecodableFrameCollector : public AssemblerEvents,
                                public DecodabilityTrackerEvents {
 public:
  explicit DecodableFrameCollector(Environment env, uint32_t ssrc);
  ~DecodableFrameCollector() = default;

  DecodableFrameCollector(const DecodableFrameCollector&) = delete;
  DecodableFrameCollector& operator=(const DecodableFrameCollector&) = delete;

  // Implements `AssemblerEvents` and `DecodabilityTrackerEvents`.
  void OnAssembledFrame(const EncodedFrame& assembled_frame) override;
  void OnDecodableFrame(const EncodedFrame& decodable_frame) override;

  DecodabilitySimulator::Stream GetStream() const;

 private:
  SequenceChecker sequence_checker_;
  Environment env_;
  const uint32_t ssrc_;

  absl::flat_hash_map</*frame_id*/ int64_t, DecodabilitySimulator::Frame>
      frame_metadatas_ RTC_GUARDED_BY(sequence_checker_);
};

class DecodabilitySimulatorStreamState
    : public RtcEventLogDriver::StreamStateInterface {
 public:
  DecodabilitySimulatorStreamState(const DecodabilitySimulator::Config& config,
                                   Environment env,
                                   uint32_t ssrc,
                                   DecodabilitySimulator::Results* absl_nonnull
                                       results)
      : collector_(env, ssrc),
        tracker_(
            env,
            DecodabilityTracker::Config{
                .max_frame_buffer_size = config.max_frame_buffer_size,
                .max_frame_buffer_history = config.max_frame_buffer_history},
            &collector_),
        assembler_(env, ssrc, &collector_, &tracker_),
        results_(*results) {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    tracker_.SetDecodedFrameIdCallback(&assembler_);
  }
  ~DecodabilitySimulatorStreamState() {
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
  DecodableFrameCollector collector_;
  DecodabilityTracker tracker_;
  Assembler assembler_;
  DecodabilitySimulator::Results& results_;
};

}  // namespace

DecodabilitySimulator::DecodabilitySimulator(Config config) : config_(config) {}

DecodabilitySimulator::Results DecodabilitySimulator::Simulate(
    const ParsedRtcEventLog& parsed_log) const {
  Results results;
  results.name = config_.name;

  auto stream_state_factory = [this, &results](Environment env, uint32_t ssrc) {
    return std::make_unique<DecodabilitySimulatorStreamState>(config_, env,
                                                              ssrc, &results);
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

DecodableFrameCollector::DecodableFrameCollector(Environment env, uint32_t ssrc)
    : env_(env), ssrc_(ssrc) {}

void DecodableFrameCollector::OnAssembledFrame(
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
  frame_metadata.rtp_timestamp = assembled_frame.RtpTimestamp();
  frame_metadata.ssrc = ssrc_;
  frame_metadata.frame_id = frame_id;
  FrameArrivalTimestamps frame_arrival =
      GetFrameArrivalTimestamps(assembled_frame);
  frame_metadata.first_packet_arrival = frame_arrival.first_packet;
  frame_metadata.last_packet_arrival = frame_arrival.last_packet;
  frame_metadata.assembled_timestamp = env_.clock().CurrentTime();
}

void DecodableFrameCollector::OnDecodableFrame(
    const EncodedFrame& decodable_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  int64_t frame_id = decodable_frame.Id();
  auto it = frame_metadatas_.find(frame_id);
  if (it == frame_metadatas_.end()) {
    RTC_LOG(LS_WARNING) << "Decodable frame_id=" << frame_id
                        << " had no assembly information collected";
    return;
  }
  auto& frame_metadata = it->second;
  frame_metadata.decodable_timestamp = env_.clock().CurrentTime();
}

DecodabilitySimulator::Stream DecodableFrameCollector::GetStream() const {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  DecodabilitySimulator::Stream stream;
  stream.frames.reserve(frame_metadatas_.size());
  for (const auto& [key, value] : frame_metadatas_) {
    stream.frames.push_back(value);
  }
  absl::c_sort(stream.frames);
  return stream;
}

}  // namespace webrtc::video_frame_simulator
