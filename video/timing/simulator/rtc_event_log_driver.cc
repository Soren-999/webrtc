/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/rtc_event_log_driver.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <utility>

#include "absl/base/nullability.h"
#include "absl/strings/string_view.h"
#include "api/environment/environment_factory.h"
#include "api/field_trials.h"
#include "api/rtp_headers.h"
#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_factory.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/events/logged_rtp_rtcp.h"
#include "logging/rtc_event_log/events/rtc_event_video_receive_stream_config.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "modules/rtp_rtcp/source/rtp_dependency_descriptor_extension.h"
#include "modules/rtp_rtcp/source/rtp_header_extensions.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"
#include "test/time_controller/simulated_time_controller.h"

namespace webrtc::video_frame_simulator {

namespace {

constexpr TimeDelta kShutdownAdvanceTimeSlack = TimeDelta::Millis(100);

}

RtcEventLogDriver::RtcEventLogDriver(
    const ParsedRtcEventLog* absl_nonnull parsed_log,
    absl::string_view field_trials_string,
    RtcEventLogDriver::StreamStateInterfaceFactory stream_state_factory)
    : time_controller_(
          std::make_unique<SimulatedTimeController>(Timestamp::Zero())),
      env_(CreateEnvironment(
          std::make_unique<webrtc::FieldTrials>(field_trials_string),
          time_controller_->GetClock(),
          time_controller_->GetTaskQueueFactory())),
      parsed_log_(*parsed_log),
      rtp_header_extension_map_(
          ParsedRtcEventLog::GetDefaultHeaderExtensionMap()),
      stream_state_factory_(std::move(stream_state_factory)),
      prev_log_timestamp_(std::nullopt),
      simulator_queue_(time_controller_->GetTaskQueueFactory()->CreateTaskQueue(
          "simulator_queue",
          TaskQueueFactory::Priority::NORMAL)) {
  processor_.AddEvents(
      parsed_log_.video_recv_configs(),
      [&](const auto& config) { OnLoggedVideoRecvConfig(config); });
  for (const auto& stream : parsed_log_.incoming_rtp_packets_by_ssrc()) {
    if (parsed_log_.GetMediaType(stream.ssrc,
                                 PacketDirection::kIncomingPacket) !=
        ParsedRtcEventLog::MediaType::VIDEO) {
      // TODO(brandtr): Verify this!
      continue;
    }
    processor_.AddEvents(stream.incoming_packets, [&](const auto& packet) {
      OnLoggedRtpPacketIncoming(packet);
    });
  }
}

void RtcEventLogDriver::Simulate() {
  processor_.ProcessEventsInOrder();

  // Attempt to get straggling frames out by advancing time a little bit after
  // the last logged event.
  time_controller_->AdvanceTime(kShutdownAdvanceTimeSlack);

  // Tear down on the queue.
  simulator_queue_->PostTask([this]() {
    RTC_DCHECK_RUN_ON(simulator_queue_.get());
    stream_states_.clear();  // Destroy components on the queue
  });
  time_controller_->AdvanceTime(TimeDelta::Zero());  // Synchronize.
}

RtpPacketReceived RtcEventLogDriver::SimulateRtpPacketReceived(
    const LoggedRtpPacketIncoming& packet) {
  RtpPacketReceived rtp_packet(&rtp_header_extension_map_);
  rtp_packet.set_arrival_time(env_.clock().CurrentTime());

  // RTP header.
  const RTPHeader& header = packet.rtp.header;
  rtp_packet.SetMarker(header.markerBit);
  rtp_packet.SetPayloadType(header.payloadType);
  rtp_packet.SetSequenceNumber(header.sequenceNumber);
  rtp_packet.SetTimestamp(header.timestamp);
  rtp_packet.SetSsrc(header.ssrc);
  // RTP header extensions.
  // We set all for completeness, even though they may not be strictly
  // necessary.
  const RTPHeaderExtension& extension = header.extension;
  if (extension.hasTransportSequenceNumber) {
    rtp_packet.SetExtension<TransportSequenceNumber>(
        extension.transportSequenceNumber);
  }
  if (extension.hasTransmissionTimeOffset) {
    rtp_packet.SetExtension<TransmissionOffset>(
        extension.transmissionTimeOffset);
  }
  if (extension.hasAbsoluteSendTime) {
    rtp_packet.SetExtension<AbsoluteSendTime>(extension.absoluteSendTime);
  }
  if (extension.hasVideoRotation) {
    rtp_packet.SetExtension<VideoOrientation>(extension.videoRotation);
  }
  rtp_packet.SetRawExtension<RtpDependencyDescriptorExtension>(
      packet.rtp.dependency_descriptor_wire_format);
  // Payload.
  rtp_packet.AllocatePayload(packet.rtp.total_length -
                             packet.rtp.header_length);
  rtp_packet.SetPadding(header.paddingLength);
  // TODO(brandtr): Other metadata.
  // rtp_packet.set_recovered(true); ???

  return rtp_packet;
}

void RtcEventLogDriver::AdvanceTime(Timestamp log_timestamp) {
  if (!prev_log_timestamp_) {
    // For the first event, set the clock in absolute terms.
    prev_log_timestamp_ = log_timestamp;
    time_controller_->AdvanceTime(log_timestamp -
                                  time_controller_->GetClock()->CurrentTime());
    return;
  }
  TimeDelta diff = log_timestamp - *prev_log_timestamp_;
  prev_log_timestamp_ = log_timestamp;
  if (diff < TimeDelta::Zero()) {
    RTC_LOG(LS_WARNING) << "Non-monotonic sequence of timestamps";
    return;
  }
  if (diff == TimeDelta::Zero()) {
    return;
  }
  time_controller_->AdvanceTime(diff);
}

void RtcEventLogDriver::OnLoggedVideoRecvConfig(
    const webrtc::LoggedVideoRecvConfig& config) {
  // Execute all events prior to the logged config event.
  AdvanceTime(config.log_time());

  uint32_t ssrc = config.config.remote_ssrc;

  simulator_queue_->PostTask([this, ssrc, config]() {
    RTC_DCHECK_RUN_ON(simulator_queue_.get());
    RTC_LOG(LS_INFO) << "OnLoggedVideoRecvConfig for ssrc=" << ssrc
                     << "at clock=" << env_.clock().CurrentTime().ms();
    if (stream_states_.contains(ssrc)) {
      RTC_LOG(LS_WARNING) << "SSRC=" << ssrc
                          << "already existed. Will overwrite it now.";
      RTC_CHECK(false) << "Figure out what to do here";
    }
    stream_states_[ssrc] = stream_state_factory_(env_, ssrc);
  });

  // Execute the logged config event itself.
  AdvanceTime(config.log_time());
}

void RtcEventLogDriver::OnLoggedRtpPacketIncoming(
    const webrtc::LoggedRtpPacketIncoming& packet) {
  AdvanceTime(packet.log_time());

  simulator_queue_->PostTask([this, packet]() {
    RTC_DCHECK_RUN_ON(simulator_queue_.get());
    if (auto it = stream_states_.find(packet.rtp.header.ssrc);
        it != stream_states_.end()) {
      RtpPacketReceived rtp_packet = SimulateRtpPacketReceived(packet);
      it->second->InsertPacket(rtp_packet);
    }
  });

  // Execute the logged packet event itself.
  AdvanceTime(packet.log_time());
}

}  // namespace webrtc::video_frame_simulator
