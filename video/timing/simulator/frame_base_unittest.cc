/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/timing/simulator/frame_base.h"

#include <cstdint>

#include "api/units/data_size.h"
#include "api/units/timestamp.h"
#include "test/gtest.h"

namespace webrtc::video_timing_simulator {
namespace {

struct TestFrame : FrameBase<TestFrame> {
  int num_packets = -1;
  DataSize size = DataSize::Zero();
  int64_t unwrapped_rtp_timestamp = -1;
  Timestamp timestamp = Timestamp::PlusInfinity();
  Timestamp ArrivalTime() const { return timestamp; }
};

TEST(FrameBaseTest, Init) {
  TestFrame test_frame;
  EXPECT_FALSE(test_frame.timestamp.IsFinite());
  EXPECT_GT(test_frame.DepartureTime(), Timestamp::Zero());
}

}  // namespace
}  // namespace webrtc::video_timing_simulator
