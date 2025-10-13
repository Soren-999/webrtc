/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_TIMING_SIMULATOR_RTC_EVENT_LOG_DRIVER_H_
#define VIDEO_TIMING_SIMULATOR_RTC_EVENT_LOG_DRIVER_H_

#include <cstdint>
#include <memory>
#include <optional>

#include "absl/base/nullability.h"
#include "absl/container/flat_hash_map.h"
#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/environment/environment.h"
#include "api/task_queue/task_queue_base.h"
#include "api/test/time_controller.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/events/logged_rtp_rtcp.h"
#include "logging/rtc_event_log/events/rtc_event_video_receive_stream_config.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "logging/rtc_event_log/rtc_event_processor.h"
#include "modules/rtp_rtcp/include/rtp_header_extension_map.h"
#include "modules/rtp_rtcp/include/rtp_rtcp_defines.h"
#include "rtc_base/thread_annotations.h"
#include "video/timing/simulator/rtp_packet_simulator.h"

namespace webrtc::video_timing_simulator {

// TODO(brandtr): launch blockers
//  * Improve docs, explaining why there are two simulators.
//  * Go through implementation and do a manual review.

// improvements for later.
// Make a list of downstream improvelements:
//  * RTT estimates for affecting RttMult.
//  * Better simulated decode.
//  * Lost packets and RTX. Do we need OSN logged?
//  * rtcp parsing in the rtpvideostreamreceiver2.

// Responsible for: environment, task queue, and driving the pipeline with
// events.
class RtcEventLogDriver {
 public:
  class StreamStateInterface {
   public:
    virtual ~StreamStateInterface() = default;
    virtual void InsertPacket(const RtpPacketReceived& rtp_packet) = 0;
  };
  using StreamStateInterfaceFactory =
      absl::AnyInvocable<std::unique_ptr<StreamStateInterface>(Environment,
                                                               uint32_t) const>;

  RtcEventLogDriver(const ParsedRtcEventLog* absl_nonnull parsed_log,
                    absl::string_view field_trials_string,
                    StreamStateInterfaceFactory stream_state_factory);
  ~RtcEventLogDriver() = default;

  RtcEventLogDriver(const RtcEventLogDriver&) = delete;
  RtcEventLogDriver& operator=(const RtcEventLogDriver&) = delete;

  void Simulate();

 private:
  // Simulation.
  // Sets the `time_controller_` simulated time to `log_timestamp`, thus
  // executing all relevant tasks on the `simulator_queue_`.
  void AdvanceTime(Timestamp log_timestamp);

  // RtcEventProcessor callbacks (running on main thread).
  void OnLoggedVideoRecvConfig(const LoggedVideoRecvConfig& config);
  void OnLoggedRtpPacketIncoming(const LoggedRtpPacketIncoming& packet);

  // Environment.
  std::unique_ptr<TimeController> time_controller_;
  Environment env_;

  // Input.
  const ParsedRtcEventLog& parsed_log_;
  const RtpHeaderExtensionMap rtp_header_extension_map_;
  StreamStateInterfaceFactory stream_state_factory_;

  // Simulator.
  RtcEventProcessor processor_;
  std::optional<Timestamp> prev_log_timestamp_;
  std::unique_ptr<TaskQueueBase, TaskQueueDeleter> simulator_queue_;
  RtpPacketSimulator packet_simulator_;
  absl::flat_hash_map<uint32_t, std::unique_ptr<StreamStateInterface>>
      stream_states_ RTC_GUARDED_BY(simulator_queue_);
};

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_RTC_EVENT_LOG_DRIVER_H_
