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
#include <string>
#include <vector>

#include "absl/base/nullability.h"
#include "absl/container/flat_hash_map.h"
#include "api/test/time_controller.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "logging/rtc_event_log/rtc_event_processor.h"
#include "modules/rtp_rtcp/include/rtp_rtcp_defines.h"
#include "video/timing/simulator/assembled_frame_simulator.h"
#include "video/timing/simulator/decodable_frame_simulator.h"
#include "video/timing/simulator/rendered_frame_simulator.h"
#include "video/timing/simulator/stream_metadata_tracker.h"

namespace webrtc {

// TODO(brandtr):
//  * Quality check in the beginning?
//  * RTX and lost packets?
//  * RTT for RttMult.
//  * Simulate decode better.
//  * Log prefix for assembled.

// A single frame simulation run.
class FrameSimulatorRun {
 public:
  struct Config {
    // Using std::function to keep `Config` copyable.
    using VideoTimingFactory =
        std::function<std::unique_ptr<VCMTiming>(Environment)>;

    // Name of this simulation run.
    std::string name;

    // Settings.
    std::string field_trials_string;
    bool enable_decodable_pipeline = true;
    DecodableFrameSimulator::Config decodable_config;
    bool enable_rendered_pipeline = true;
    RenderedFrameSimulator::Config rendered_config;
    VideoTimingFactory video_timing_factory = [](Environment env) {
      return std::make_unique<VCMTiming>(&env.clock(), env.field_trials());
    };
  };
  struct StreamResults {
    uint32_t ssrc;
    std::vector<FrameMetadata> frame_metadata;
    std::vector<FeedbackMetadata> feedback_metadata;
  };
  struct Results {
    // Name of the simulation run.
    std::string name;
    std::vector<StreamResults> stream_results;
  };

  FrameSimulatorRun(Config config,
                    const ParsedRtcEventLog* absl_nonnull parsed_log);
  ~FrameSimulatorRun();

  FrameSimulatorRun(const FrameSimulatorRun&) = delete;
  FrameSimulatorRun& operator=(const FrameSimulatorRun&) = delete;

  Results Simulate();

 private:
  class StreamSimulator {
   public:
    StreamSimulator(Environment env, Config config, uint32_t ssrc);
    ~StreamSimulator();

    void InsertLoggedPacket(
        const webrtc::LoggedRtpPacketIncoming& logged_packet);

   private:
    RtpPacketReceived SimulateRtpPacketReceived(
        const LoggedRtpPacketIncoming& packet);

    // Inputs.
    const RtpHeaderExtensionMap rtp_header_extension_map_;
    RtpPacketReceived packet_prototype_;

    // Simulators.
    std::unique_ptr<DecodableFrameSimulator> decodable_frame_simulator_;
    std::unique_ptr<AssembledFrameSimulator>
        assembled_frame_simulator_for_decodable_;
    std::unique_ptr<RenderedFrameSimulator> rendered_frame_simulator_;
    std::unique_ptr<AssembledFrameSimulator>
        assembled_frame_simulator_for_rendered_;

    // Output.
    StreamMetadataTracker stream_metadata_tracker_;
  };

  void IncrementTime(Timestamp log_timestamp);

  // RtcEventProcessor callbacks (running on main thread).
  void OnLoggedVideoRecvConfig(const LoggedVideoRecvConfig& config);
  void OnLoggedRtpPacketIncoming(const LoggedRtpPacketIncoming& packet);

  // Environment.
  Config config_;
  std::unique_ptr<TimeController> time_controller_;
  Environment env_;
  bool has_run_;  // TODO(brandtr): Replace with an implicit check?

  // Input.
  const ParsedRtcEventLog& parsed_log_;

  // Simulator.
  RtcEventProcessor processor_;
  std::optional<Timestamp> prev_log_timestamp_;
  std::unique_ptr<TaskQueueBase, TaskQueueDeleter> simulator_queue_;
  absl::flat_hash_map<uint32_t, std::unique_ptr<StreamSimulator>>
      stream_simulators_ RTC_GUARDED_BY(simulator_queue_);
};

class FrameSimulator {
 public:
  explicit FrameSimulator(const ParsedRtcEventLog* absl_nonnull parsed_log);
  ~FrameSimulator();

  FrameSimulator(const FrameSimulator&) = delete;
  FrameSimulator& operator=(const FrameSimulator&) = delete;

  std::vector<FrameSimulatorRun::Results> Simulate(
      ArrayView<FrameSimulatorRun::Config> configs);

 private:
  const ParsedRtcEventLog& parsed_log_;
};

}  // namespace webrtc

#endif  // VIDEO_TIMING_SIMULATOR_FRAME_SIMULATOR_H_
