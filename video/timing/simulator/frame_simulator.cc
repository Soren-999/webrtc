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
#include <utility>

#include "api/task_queue/task_queue_factory.h"
#include "api/test/create_time_controller.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "logging/rtc_event_log/rtc_event_processor.h"
#include "modules/rtp_rtcp/source/rtp_dependency_descriptor_extension.h"
#include "modules/rtp_rtcp/source/rtp_header_extensions.h"
#include "test/create_test_environment.h"

namespace webrtc {

namespace {

constexpr int kPacketSizeBytes = 1500;

}  // namespace

FrameSimulatorRun::FrameSimulatorRun(Config config,
                                     const ParsedRtcEventLog* absl_nonnull
                                         parsed_log)
    : config_(config),
      time_controller_(CreateSimulatedTimeController()),
      env_(CreateTestEnvironment(CreateTestEnvironmentOptions{
          .field_trials = config.field_trials_string,
          .time = time_controller_.get(),
      })),
      has_run_(false),
      parsed_log_(*parsed_log),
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

FrameSimulatorRun::~FrameSimulatorRun() = default;

FrameSimulatorRun::Results FrameSimulatorRun::Simulate() {
  RTC_CHECK(!has_run_) << "This class only supports simulating once";

  // Config validation.
  if (!config_.enable_decodable_pipeline && !config_.enable_rendered_pipeline) {
    RTC_LOG(LS_ERROR) << "At least one pipeline must be enabled";
    // TODO(brandtr): RTCErrorOr<Results> ?
    return Results();
  }

  // Main simulation.
  processor_.ProcessEventsInOrder();

  // Attempt to get straggling frames out, by advancing time a little bit after
  // the last logged event.
  time_controller_->AdvanceTime(TimeDelta::Millis(100));

  // Tear down.
  simulator_queue_->PostTask([this] {
    RTC_DCHECK_RUN_ON(simulator_queue_.get());
    stream_simulators_.clear();
  });
  time_controller_->AdvanceTime(
      TimeDelta::Millis(1));  // This executes the task above.

  return Results();
}

void FrameSimulatorRun::IncrementTime(Timestamp log_timestamp) {
  if (!prev_log_timestamp_.has_value()) {
    prev_log_timestamp_ = log_timestamp;
    return;
  }
  TimeDelta diff = log_timestamp - *prev_log_timestamp_;
  if (diff < TimeDelta::Zero()) {
    RTC_LOG(LS_WARNING) << "Non-monotonic sequence of timestamps";
    prev_log_timestamp_ = log_timestamp;
    return;
  }
  if (diff == TimeDelta::Zero()) {
    return;
  }
  time_controller_->AdvanceTime(diff);
  prev_log_timestamp_ = log_timestamp;
}

void FrameSimulatorRun::OnLoggedVideoRecvConfig(
    const webrtc::LoggedVideoRecvConfig& config) {
  IncrementTime(config.log_time());

  simulator_queue_->PostTask([this, config]() {
    RTC_DCHECK_RUN_ON(simulator_queue_.get());
    uint32_t ssrc = config.config.remote_ssrc;
    RTC_LOG(LS_INFO) << "OnLoggedVideoRecvConfig for ssrc=" << ssrc
                     << "at clock="
                     << env_.clock().CurrentTime().seconds<int>();
    if (stream_simulators_.find(ssrc) != stream_simulators_.end()) {
      RTC_LOG(LS_WARNING) << "SSRC=" << ssrc
                          << "already existed. Will overwrite it now.";
    }
    stream_simulators_[ssrc] =
        std::make_unique<StreamSimulator>(env_, config_, ssrc);
  });
}

void FrameSimulatorRun::OnLoggedRtpPacketIncoming(
    const webrtc::LoggedRtpPacketIncoming& packet) {
  IncrementTime(packet.log_time());

  simulator_queue_->PostTask([this, packet]() {
    RTC_DCHECK_RUN_ON(simulator_queue_.get());
    if (auto it = stream_simulators_.find(packet.rtp.header.ssrc);
        it != stream_simulators_.end()) {
      it->second->InsertLoggedPacket(packet);
    }
  });
}

FrameSimulatorRun::StreamSimulator::StreamSimulator(Environment env,
                                                    Config config,
                                                    uint32_t ssrc)
    : rtp_header_extension_map_(
          ParsedRtcEventLog::GetDefaultHeaderExtensionMap()),
      packet_prototype_(&rtp_header_extension_map_) {
  packet_prototype_.AllocatePayload(kPacketSizeBytes);

  // Decodable frames.
  if (config.enable_decodable_pipeline) {
    decodable_frame_simulator_ = std::make_unique<DecodableFrameSimulator>(
        env, ssrc, config.decodable_config, &stream_metadata_tracker_);
    DecodableFrameSimulator* d_ptr = decodable_frame_simulator_.get();
    assembled_frame_simulator_for_decodable_ =
        std::make_unique<AssembledFrameSimulator>(
            env, ssrc, &stream_metadata_tracker_,
            [d_ptr](std::unique_ptr<EncodedFrame> encoded_frame) {
              d_ptr->InsertFrame(std::move(encoded_frame));
            });
    AssembledFrameSimulator* a1_ptr =
        assembled_frame_simulator_for_decodable_.get();
    d_ptr->SetDecodedCb(
        [a1_ptr](int64_t frame_id) { a1_ptr->OnDecodedFrameId(frame_id); });
  }

  // Dejittered frames.
  if (config.enable_rendered_pipeline) {
    rendered_frame_simulator_ = std::make_unique<RenderedFrameSimulator>(
        env, ssrc, config.rendered_config, config.video_timing_factory(env),
        &stream_metadata_tracker_);
    RenderedFrameSimulator* r_ptr = rendered_frame_simulator_.get();
    assembled_frame_simulator_for_rendered_ =
        std::make_unique<AssembledFrameSimulator>(
            env, ssrc, &stream_metadata_tracker_,
            [r_ptr](std::unique_ptr<EncodedFrame> encoded_frame) {
              r_ptr->InsertFrame(std::move(encoded_frame));
            });
    AssembledFrameSimulator* a2_ptr =
        assembled_frame_simulator_for_rendered_.get();
    r_ptr->SetDecodedCb(
        [a2_ptr](int64_t frame_id) { a2_ptr->OnDecodedFrameId(frame_id); });
  }
}

FrameSimulatorRun::StreamSimulator::~StreamSimulator() = default;

void FrameSimulatorRun::StreamSimulator::InsertLoggedPacket(
    const webrtc::LoggedRtpPacketIncoming& logged_packet) {
  RtpPacketReceived rtp_packet = SimulateRtpPacketReceived(logged_packet);
  // TODO(brandtr): Expand the comments below.
  // One pipeline for simulated packets -> decodable frames.
  assembled_frame_simulator_for_decodable_->InsertPacket(rtp_packet);
  // Another pipeline for simulated packets -> decoded and rendered frames.
  assembled_frame_simulator_for_rendered_->InsertPacket(rtp_packet);
}

RtpPacketReceived FrameSimulatorRun::StreamSimulator::SimulateRtpPacketReceived(
    const LoggedRtpPacketIncoming& packet) {
  RtpPacketReceived rtp_packet =
      packet_prototype_;  // For sharing of CoW buffers.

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
  // Payload.
  rtp_packet.AllocatePayload(packet.rtp.total_length -
                             packet.rtp.header_length);
  rtp_packet.SetPadding(header.paddingLength);
  // TODO(brandtr): Other metadata.
  // rtp_packet.set_recovered(true); ???

  return rtp_packet;
}

FrameSimulator::FrameSimulator(const ParsedRtcEventLog* absl_nonnull parsed_log)
    : parsed_log_(*parsed_log) {}

FrameSimulator::~FrameSimulator() = default;

std::vector<FrameSimulatorRun::Results> FrameSimulator::Simulate(
    ArrayView<FrameSimulatorRun::Config> configs) {
  std::vector<FrameSimulatorRun::Results> all_results;
  for (const auto& config : configs) {
    FrameSimulatorRun simulator_run(config, &parsed_log_);
    all_results.push_back(simulator_run.Simulate());
  }
  return all_results;
}

}  // namespace webrtc
