/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/test_utils.h"

#include <cstdint>
#include <memory>
#include <string>
#include <utility>

#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/environment/environment.h"
#include "api/rtc_event_log/rtc_event.h"
#include "api/rtc_event_log/rtc_event_log_factory.h"
#include "api/rtc_event_log_output.h"
#include "api/rtp_packet_info.h"
#include "api/rtp_packet_infos.h"
#include "api/task_queue/task_queue_factory.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "api/video/encoded_frame.h"
#include "logging/rtc_event_log/events/rtc_event_video_receive_stream_config.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "logging/rtc_event_log/rtc_stream_config.h"
#include "rtc_base/checks.h"
#include "test/create_test_environment.h"
#include "test/fake_encoded_frame.h"

namespace webrtc::video_timing_simulator {

constexpr int kFrameSizeBytes = 2000;
constexpr int kPayloadType = 96;

EncodedFrameBuilderGenerator::EncodedFrameBuilderGenerator(
    const Environment& env)
    : env_(env) {}
EncodedFrameBuilderGenerator::~EncodedFrameBuilderGenerator() = default;

EncodedFrameBuilderGenerator::BuilderWithFrameId
EncodedFrameBuilderGenerator::NextEncodedFrameBuilder() {
  test::FakeFrameBuilder builder;
  Timestamp now = env_.clock().CurrentTime();
  builder = builder.Time(rtp_timestamp_)
                .Id(frame_id_)
                .AsLast()
                .SpatialLayer(0)
                .ReceivedTime(now)
                .Size(kFrameSizeBytes)
                .PayloadType(kPayloadType)
                .PacketInfos(RtpPacketInfos(
                    {RtpPacketInfo(kSsrc, /*csrcs=*/{}, rtp_timestamp_, now)}));
  BuilderWithFrameId ret = {.builder = builder, .frame_id = frame_id_};

  // 30 fps.
  rtp_timestamp_ += 3000;
  ++frame_id_;

  return ret;
}

SingleLayerEncodedFrameGenerator::SingleLayerEncodedFrameGenerator(
    const Environment& env)
    : builder_generator_(env) {}
SingleLayerEncodedFrameGenerator::~SingleLayerEncodedFrameGenerator() = default;

std::unique_ptr<EncodedFrame>
SingleLayerEncodedFrameGenerator::NextEncodedFrame() {
  EncodedFrameBuilderGenerator::BuilderWithFrameId builder_and_frame_id =
      builder_generator_.NextEncodedFrameBuilder();
  if (builder_and_frame_id.frame_id == 0) {
    // Keyframe.
    return builder_and_frame_id.builder.Build();
  }
  return builder_and_frame_id.builder.Refs({builder_and_frame_id.frame_id - 1})
      .Build();
}

TemporalLayersEncodedFrameGenerator::TemporalLayersEncodedFrameGenerator(
    const Environment& env)
    : builder_generator_(env) {}
TemporalLayersEncodedFrameGenerator::~TemporalLayersEncodedFrameGenerator() =
    default;

std::unique_ptr<EncodedFrame>
TemporalLayersEncodedFrameGenerator::NextEncodedFrame() {
  EncodedFrameBuilderGenerator::BuilderWithFrameId builder_and_frame_id =
      builder_generator_.NextEncodedFrameBuilder();
  int64_t frame_id = builder_and_frame_id.frame_id;
  if (frame_id == 0) {
    // Keyframe.
    return builder_and_frame_id.builder.Build();
  }
  test::FakeFrameBuilder builder = builder_and_frame_id.builder;
  int64_t mod = frame_id % kNumTemporalLayers;
  if (mod == 0) {
    // The keyframe is handled above.
    RTC_CHECK_GE(frame_id, 4);
    return builder.Refs({frame_id - 4}).Build();
  } else if (mod == 1) {
    RTC_CHECK_GE(frame_id, 1);
    return builder.Refs({frame_id - 1}).Build();
  } else if (mod == 2) {
    RTC_CHECK_GE(frame_id, 2);
    return builder.Refs({frame_id - 2}).Build();
  } else if (mod == 3) {
    RTC_CHECK_GE(frame_id, 3);
    return builder.Refs({frame_id - 1}).Build();
  }
  RTC_CHECK_NOTREACHED();
  return test::FakeFrameBuilder().Build();
}

// Implementation of `RtcEventLogOutput` that parses the serialized log
// into a `ParsedRtcEventLog` during destruction.
class ParsingRtcEventLogOutput : public RtcEventLogOutput {
 public:
  explicit ParsingRtcEventLogOutput(
      absl::AnyInvocable<void(std::unique_ptr<ParsedRtcEventLog>)> callback)
      : callback_(std::move(callback)) {}

  ~ParsingRtcEventLogOutput() override {
    auto parsed_log = std::make_unique<ParsedRtcEventLog>();
    ParsedRtcEventLog::ParseStatus status =
        parsed_log->ParseString(serialized_log_);
    if (status.ok()) {
      callback_(std::move(parsed_log));
    }
  }

  // Implements `RtcEventLogOutput`.
  bool IsActive() const override { return true; }
  bool Write(absl::string_view output) override {
    serialized_log_.append(output);
    return true;
  }
  void Flush() override {}

 private:
  absl::AnyInvocable<void(std::unique_ptr<ParsedRtcEventLog>)> callback_;
  std::string serialized_log_;
};

ParsedRtcEventLogBuilder::ParsedRtcEventLogBuilder()
    : log_clock_(Timestamp::Seconds(10000)),
      log_env_(CreateTestEnvironment(
          CreateTestEnvironmentOptions{.time = &log_clock_})),
      log_(RtcEventLogFactory().Create(log_env_)),
      parsed_log_(nullptr) {
  log_->StartLogging(std::make_unique<ParsingRtcEventLogOutput>(
                         [this](std::unique_ptr<ParsedRtcEventLog> parsed_log) {
                           parsed_log_ = std::move(parsed_log);
                         }),
                     /*output_period_ms=*/5000);
}

ParsedRtcEventLogBuilder::~ParsedRtcEventLogBuilder() = default;

void ParsedRtcEventLogBuilder::LogVideoRecvConfig(uint32_t ssrc) {
  auto config = std::make_unique<rtclog::StreamConfig>();
  config->remote_ssrc = ssrc;
  Log(std::make_unique<RtcEventVideoReceiveStreamConfig>(std::move(config)));
}

void ParsedRtcEventLogBuilder::Log(std::unique_ptr<RtcEvent> event) {
  log_->Log(std::move(event));
}

std::unique_ptr<ParsedRtcEventLog> ParsedRtcEventLogBuilder::Build() {
  log_->StopLogging();
  log_.reset();  // This will implicitly destruct the output object, which will
                 // trigger the callback to be called.
  RTC_CHECK(parsed_log_);
  return std::move(parsed_log_);
}

SimulatedTimeTestFixture::SimulatedTimeTestFixture()
    : time_controller_(/*start_time=*/Timestamp::Seconds(10000)),
      env_(CreateTestEnvironment(
          CreateTestEnvironmentOptions{.time = &time_controller_})),
      queue_(env_.task_queue_factory().CreateTaskQueue(
          "test_queue",
          TaskQueueFactory::Priority::NORMAL)),
      queue_ptr_(queue_.get()) {}

SimulatedTimeTestFixture::~SimulatedTimeTestFixture() = default;

void SimulatedTimeTestFixture::SendTask(absl::AnyInvocable<void() &&> task) {
  queue_->PostTask(std::move(task));
  time_controller_.AdvanceTime(TimeDelta::Zero());
}

}  // namespace webrtc::video_timing_simulator
