/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "video/timing/simulator/assembler.h"

#include <cstdint>
#include <memory>

#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_base.h"
#include "api/video/encoded_frame.h"
#include "modules/rtp_rtcp/source/rtp_dependency_descriptor_extension.h"
#include "modules/rtp_rtcp/source/rtp_dependency_descriptor_writer.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "rtc_base/numerics/divide_round.h"
#include "rtc_base/thread_annotations.h"
#include "test/create_test_environment.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/time_controller/simulated_time_controller.h"
#include "video/timing/simulator/rtp_packet_simulator.h"

namespace webrtc::video_frame_simulator {
namespace {

constexpr int kBaseRtpHeaderSize = 12;
constexpr uint32_t kSsrc = 123;

using ::testing::_;

class MockAssemblerEvents : public AssemblerEvents {
 public:
  MOCK_METHOD(void,
              OnAssembledFrame,
              (const EncodedFrame& assembled_frame),
              (override));
};

class MockAssembledFrameCallback : public AssembledFrameCallback {
 public:
  MOCK_METHOD(void,
              OnAssembledFrame,
              (std::unique_ptr<EncodedFrame> encoded_frame),
              (override));
};

// The `Assembler` should be run on a task queue, so we use a fixture to do
// that.
class AssemblerTest : public ::testing::Test {
 protected:
  AssemblerTest()
      : time_controller_(/*start_time=*/Timestamp::Seconds(10000)),
        env_(CreateTestEnvironment(
            CreateTestEnvironmentOptions{.time = &time_controller_})),
        queue_(env_.task_queue_factory().CreateTaskQueue(
            "test_queue",
            TaskQueueFactory::Priority::NORMAL)),
        queue_ptr_(queue_.get()),
        packet_simulator_(env_) {
    SendTask([this]() {
      RTC_DCHECK_RUN_ON(queue_ptr_);
      assembler_ = std::make_unique<Assembler>(env_, kSsrc, &assembler_events_,
                                               &assembled_frame_cb_);
    });
  }
  ~AssemblerTest() {
    SendTask([this]() {
      RTC_DCHECK_RUN_ON(queue_ptr_);
      assembler_.reset();
    });
  }

  // Post a task and synchronize.
  void SendTask(absl::AnyInvocable<void() &&> task) {
    queue_->PostTask(std::move(task));
    time_controller_.AdvanceTime(TimeDelta::Zero());
  }

  void InsertPacket(const RtpPacketReceived& rtp_packet) {
    SendTask([this, &rtp_packet]() {
      RTC_DCHECK_RUN_ON(queue_ptr_);
      assembler_->InsertPacket(rtp_packet);
    });
  }

  // Environment.
  GlobalSimulatedTimeController time_controller_;
  Environment env_;
  std::unique_ptr<TaskQueueBase, TaskQueueDeleter> queue_;
  TaskQueueBase* queue_ptr_;

  // Helpers.
  RtpPacketSimulator packet_simulator_;

  // Expectations.
  MockAssemblerEvents assembler_events_;
  MockAssembledFrameCallback assembled_frame_cb_;

  // Object under test.
  std::unique_ptr<Assembler> assembler_ RTC_GUARDED_BY(queue_ptr_);
};

TEST_F(AssemblerTest, AssemblesSinglePacketFrame) {
  // Basic RTP header.
  RTPHeader logged_rtp_header;
  logged_rtp_header.markerBit = 1;
  logged_rtp_header.payloadType = 98;
  logged_rtp_header.sequenceNumber = 123;
  logged_rtp_header.timestamp = 5235235;
  logged_rtp_header.ssrc = 83653358;
  LoggedRtpPacketIncoming logged_packet(
      /*timestamp=*/Timestamp::Millis(123456789), logged_rtp_header,
      /*header_length=*/kBaseRtpHeaderSize,
      /*total_length=*/1200);

  // Dependency descriptor.
  FrameDependencyStructure frame_dependency_structure;
  frame_dependency_structure.num_decode_targets = 1;
  frame_dependency_structure.templates = {
      FrameDependencyTemplate().Dtis("S"),
      FrameDependencyTemplate().Dtis("S").FrameDiffs({1}),
  };

  DependencyDescriptor keyframe_descriptor;
  keyframe_descriptor.first_packet_in_frame = true;
  keyframe_descriptor.last_packet_in_frame = true;
  keyframe_descriptor.frame_dependencies =
      frame_dependency_structure.templates[0];
  keyframe_descriptor.frame_number = 0;
  keyframe_descriptor.attached_structure =
      std::make_unique<FrameDependencyStructure>(frame_dependency_structure);

  // DependencyDescriptor deltaframe1_descriptor;
  // keyframe_descriptor.first_packet_in_frame = true;
  // keyframe_descriptor.last_packet_in_frame = true;
  // deltaframe1_descriptor.frame_dependencies =
  // frame_dependency_structure.templates[1];
  // deltaframe1_descriptor.frame_number = 1;

  RtpDependencyDescriptorWriter size_calculator(
      /*data=*/{}, frame_dependency_structure, ~uint32_t{0},
      keyframe_descriptor);
  logged_packet.rtp.dependency_descriptor_wire_format.resize(
      DivideRoundUp(size_calculator.ValueSizeBits(), 8));
  RtpDependencyDescriptorWriter bits_writer(
      logged_packet.rtp.dependency_descriptor_wire_format,
      frame_dependency_structure, ~uint32_t{0}, keyframe_descriptor);
  bits_writer.Write();
  EXPECT_FALSE(logged_packet.rtp.dependency_descriptor_wire_format.empty());

  RtpPacketReceived rtp_packet =
      packet_simulator_.SimulateRtpPacketReceived(logged_packet);
  EXPECT_TRUE(rtp_packet.HasExtension<RtpDependencyDescriptorExtension>());

  EXPECT_CALL(assembler_events_, OnAssembledFrame(_)).Times(1);
  EXPECT_CALL(assembled_frame_cb_, OnAssembledFrame(_)).Times(1);
  InsertPacket(rtp_packet);
}

}  // namespace
}  // namespace webrtc::video_frame_simulator
