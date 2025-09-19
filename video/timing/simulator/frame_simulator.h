/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef VIDEO_TIMING_SIMULATOR_FRAME_SIMULATOR_H_
#define VIDEO_TIMING_SIMULATOR_FRAME_SIMULATOR_H_

#include <memory>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "api/test/time_controller.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "logging/rtc_event_log/rtc_event_processor.h"
#include "rtc_base/thread_annotations.h"
#include "video/timing/simulator/assembled_frame_simulator.h"
#include "video/timing/simulator/decodable_frame_simulator.h"
#include "video/timing/simulator/metadata_tracker.h"
#include "video/timing/simulator/rendered_frame_simulator.h"

namespace webrtc {

// general feedback
// pass by pointer to the constructor! then store as reference.

// This class is under development. Do not use.
// One of these per simulation run. Runs on a task queue.
// Sub-things use TaskQueue::Current().
// The Timecontroller is injected, since it changes global state (unfortunately)
class FrameSimulatorRun {
 public:
  struct Results {
    std::vector<FrameMetadata> frame_metadata;
    std::vector<FeedbackMetadata> feedback_metadata;
  };

  FrameSimulatorRun(Environment env,
                    TimeController& time_controller,
                    const ParsedRtcEventLog& parsed_log);
  ~FrameSimulatorRun();

  FrameSimulatorRun(const FrameSimulatorRun&) = delete;
  FrameSimulatorRun& operator=(const FrameSimulatorRun&) = delete;

  // TODO(brandtr):
  //  - Quality check at the beginning.
  //  - Config struct? Field trials? ...?
  //  - SequenceCheckers.
  RTCErrorOr<Results> Simulate();

 private:
  // Simulates a production `RtpPacketReceived` from a
  // `LoggedRtpPacketIncoming`.
  RtpPacketReceived SimulateRtpPacketReceived(
      const LoggedRtpPacketIncoming& packet);

  void IncrementTime(Timestamp log_timestamp);

  // RtcEventProcessor callbacks (running on main thread).
  void OnLoggedVideoRecvConfig(const LoggedVideoRecvConfig& config);
  void OnLoggedRtpPacketIncoming(const LoggedRtpPacketIncoming& packet);

  Environment env_;
  TimeController& time_controller_;

  // Input.
  const RtpHeaderExtensionMap rtp_header_extension_map_;
  const ParsedRtcEventLog& parsed_log_;

  // Simulator.
  // All packet processing is dispatched to `simulator_queue_`.
  // TODO(brandtr): Sequence checker, or something?
  RtcEventProcessor processor_;
  std::optional<Timestamp> prev_log_timestamp_;
  std::unique_ptr<TaskQueueBase, TaskQueueDeleter> simulator_queue_;
  // Per-SSRC state. If an SSRC exists in one of the maps, it should exist in
  // all of the maps.
  absl::flat_hash_map<uint32_t, RtpPacketReceived> packets_;
  absl::flat_hash_map<uint32_t, std::unique_ptr<DecodableFrameSimulator>>
      decodable_frame_simulators_;
  absl::flat_hash_map<uint32_t, std::unique_ptr<AssembledFrameSimulator>>
      assembled_frame_simulators_for_decodable_;
  absl::flat_hash_map<uint32_t, std::unique_ptr<RenderedFrameSimulator>>
      rendered_frame_simulators_;
  absl::flat_hash_map<uint32_t, std::unique_ptr<AssembledFrameSimulator>>
      assembled_frame_simulators_for_rendered_;

  // Output.
  bool has_run_;
  MetadataTracker metadata_tracker_;
};

}  // namespace webrtc

#endif  // VIDEO_TIMING_SIMULATOR_FRAME_SIMULATOR_H_
