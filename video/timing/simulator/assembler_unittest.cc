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
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "rtc_base/task_queue_for_test.h"
#include "rtc_base/thread_annotations.h"
#include "test/create_test_environment.h"
#include "test/gmock.h"
#include "test/gtest.h"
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
      : queue_ptr_(queue_.Get()),
        env_(CreateTestEnvironment()),
        packet_simulator_(env_) {
    queue_.SendTask([this]() {
      RTC_DCHECK_RUN_ON(queue_ptr_);
      assembler_ = std::make_unique<Assembler>(env_, kSsrc, &assembler_events_,
                                               &assembled_frame_cb_);
    });
  }
  ~AssemblerTest() {
    queue_.SendTask([this]() {
      RTC_DCHECK_RUN_ON(queue_ptr_);
      assembler_.reset();
    });
  }

  void InsertPacket(const RtpPacketReceived& rtp_packet) {
    queue_.SendTask([this, &rtp_packet]() {
      RTC_DCHECK_RUN_ON(queue_ptr_);
      assembler_->InsertPacket(rtp_packet);
    });
  }

  // Environment.
  TaskQueueForTest queue_;
  TaskQueueBase* queue_ptr_;
  Environment env_;

  // Helpers.
  RtpPacketSimulator packet_simulator_;

  // Expectations.
  MockAssemblerEvents assembler_events_;
  MockAssembledFrameCallback assembled_frame_cb_;

  // Object under test.
  std::unique_ptr<Assembler> assembler_ RTC_GUARDED_BY(queue_ptr_);
};

TEST_F(AssemblerTest, AssemblesSinglePacketFrame) {
  RTPHeader logged_rtp_header;
  logged_rtp_header.markerBit = 1;
  logged_rtp_header.payloadType = 98;
  logged_rtp_header.sequenceNumber = 123;
  logged_rtp_header.timestamp = 5235235;
  logged_rtp_header.ssrc = 83653358;
  LoggedRtpPacketIncoming logged_packet(
      /*timestamp=*/Timestamp::Millis(123456789), logged_rtp_header,
      /*header_length=*/kBaseRtpHeaderSize,
      /*total_length=*/kBaseRtpHeaderSize);
  RtpPacketReceived rtp_packet =
      packet_simulator_.SimulateRtpPacketReceived(logged_packet);

  InsertPacket(rtp_packet);

  EXPECT_CALL(assembler_events_, OnAssembledFrame(_)).Times(1);
}

}  // namespace
}  // namespace webrtc::video_frame_simulator
