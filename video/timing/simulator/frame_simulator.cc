/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/frame_simulator.h"

#include <memory>

#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_factory.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "logging/rtc_event_log/rtc_event_processor.h"
#include "modules/rtp_rtcp/source/rtp_dependency_descriptor_extension.h"
#include "modules/rtp_rtcp/source/rtp_header_extensions.h"
#include "modules/video_coding/timing/timing.h"
#include "rtc_base/event.h"
#include "video/timing/simulator/decodable_frame_simulator.h"
#include "video/timing/simulator/metadata_tracker.h"

namespace webrtc {

namespace {

constexpr int kPacketSizeBytes = 1500;

}  // namespace

FrameSimulatorRun::FrameSimulatorRun(Environment env,
                                     TimeController& time_controller,
                                     const ParsedRtcEventLog& parsed_log,
                                     std::unique_ptr<VCMTiming> video_timing)
    : env_(env),
      time_controller_(time_controller),
      rtp_header_extension_map_(
          ParsedRtcEventLog::GetDefaultHeaderExtensionMap()),
      parsed_log_(parsed_log),
      video_timing_(std::move(video_timing)),
      prev_log_timestamp_(std::nullopt),
      simulator_queue_(time_controller_.GetTaskQueueFactory()->CreateTaskQueue(
          "simulator_queue",
          TaskQueueFactory::Priority::NORMAL)),
      has_run_(false) {
  processor_.AddEvents(parsed_log_.video_recv_configs(),
                       [&](const webrtc::LoggedVideoRecvConfig& config) {
                         OnLoggedVideoRecvConfig(config);
                       });
  for (const auto& stream : parsed_log_.incoming_rtp_packets_by_ssrc()) {
    // TODO(brandtr): Check media type here! Only loop over video packets.
    processor_.AddEvents(stream.incoming_packets,
                         [&](const webrtc::LoggedRtpPacketIncoming& packet) {
                           OnLoggedRtpPacketIncoming(packet);
                         });
  }
}

FrameSimulatorRun::~FrameSimulatorRun() = default;

RTCErrorOr<FrameSimulatorRun::Results> FrameSimulatorRun::Simulate() {
  RTC_CHECK(!has_run_) << "This class only supports simulating once";

  printf("::Simulate\n");

  // Main simulation.
  processor_.ProcessEventsInOrder();
  
  time_controller_.AdvanceTime(TimeDelta::Seconds(5));

  printf("posting final task\n");
  // Post a final task to signal completion.
  Event done_event;
  simulator_queue_->PostTask([this, &done_event] {
    printf("runnign final task\n");
    assembled_frame_simulators_.clear();
    rendered_frame_simulators_.clear();
    decodable_frame_simulators_.clear();
    packets_.clear();
    done_event.Set();
  });

  printf("started waiting for final task\n");

  // Wait for the final task to execute.
  time_controller_.AdvanceTime(TimeDelta::Seconds(5));
  done_event.Wait(TimeDelta::Seconds(5));

    printf("finished waiting for final task\n");

  // Return the results as a set of structs.
  return Results();
}

RtpPacketReceived FrameSimulatorRun::SimulateRtpPacketReceived(
    const LoggedRtpPacketIncoming& packet) {
  uint32_t ssrc = packet.rtp.header.ssrc;
  RTC_CHECK(packets_.find(ssrc) != packets_.end());
  RtpPacketReceived rtp_packet = packets_[ssrc];  // For sharing of CoW buffers.

  rtp_packet.Clear();
  rtp_packet.set_arrival_time(packet.log_time());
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
  if (rtp_packet.HasExtension<RtpDependencyDescriptorExtension>()) {
  }
  // Payload.
  rtp_packet.AllocatePayload(packet.rtp.total_length -
                             packet.rtp.header_length);
  rtp_packet.SetPadding(header.paddingLength);
  // TODO(brandtr): Other metadata.
  // rtp_packet.set_recovered(true); ???

  return rtp_packet;
}

void FrameSimulatorRun::IncrementTime(Timestamp log_timestamp) {
  if (!prev_log_timestamp_.has_value()) {
    prev_log_timestamp_ = log_timestamp;
    return;
  }
  TimeDelta diff = log_timestamp - *prev_log_timestamp_;
  if (diff < TimeDelta::Zero()) {
    RTC_LOG(LS_WARNING) << "Non-monotonic sequence of timestamps";
    printf("shit\n");
    prev_log_timestamp_ = log_timestamp;
    return;
  }
  if (diff == TimeDelta::Zero()) {
    return;
  }
  time_controller_.AdvanceTime(diff);
  prev_log_timestamp_ = log_timestamp;
}

void FrameSimulatorRun::OnLoggedVideoRecvConfig(
    const webrtc::LoggedVideoRecvConfig& config) {
  IncrementTime(config.log_time());

  simulator_queue_->PostTask([this, config]() {
    // TODO(brandtr): RTX?
    uint32_t ssrc = config.config.remote_ssrc;
    auto [it, ret] = packets_.emplace(ssrc, &rtp_header_extension_map_);
    if (!ret) {
      RTC_LOG(LS_INFO) << "LoggedVideoRecvConfig already existed for ssrc="
                       << ssrc;
    }
    if (it == packets_.end()) {
      RTC_LOG(LS_ERROR) << "Insertion failed";
      return;
    }
    it->second.AllocatePayload(kPacketSizeBytes);
    decodable_frame_simulators_[ssrc] =
        std::make_unique<DecodableFrameSimulator>(env_, metadata_tracker_);
    DecodableFrameSimulator* d_ptr = decodable_frame_simulators_[ssrc].get();
    rendered_frame_simulators_[ssrc] = std::make_unique<RenderedFrameSimulator>(
        env_, video_timing_.get(), metadata_tracker_);
    RenderedFrameSimulator* r_ptr = rendered_frame_simulators_[ssrc].get();
    assembled_frame_simulators_[ssrc] =
        std::make_unique<AssembledFrameSimulator>(
            env_, metadata_tracker_,
            [d_ptr](std::unique_ptr<EncodedFrame> encoded_frame) {
              d_ptr->InsertFrame(std::move(encoded_frame));
            },
            [r_ptr](std::unique_ptr<EncodedFrame> encoded_frame) {
              r_ptr->InsertFrame(std::move(encoded_frame));
            });
  });
}

void FrameSimulatorRun::OnLoggedRtpPacketIncoming(
    const webrtc::LoggedRtpPacketIncoming& packet) {
  IncrementTime(packet.log_time());

  simulator_queue_->PostTask([this, packet]() {
    uint32_t ssrc = packet.rtp.header.ssrc;
    if (auto it = packets_.find(ssrc); it == packets_.end()) {
      // Discard packets from unregistered SSRCs.
      return;
    }

    RtpPacketReceived rtp_packet = SimulateRtpPacketReceived(packet);

    if (auto it = assembled_frame_simulators_.find(ssrc);
        it != assembled_frame_simulators_.end()) {
      it->second->InsertPacket(rtp_packet);
    }
  });
}

}  // namespace webrtc
