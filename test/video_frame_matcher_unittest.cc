/*
 * Copyright 2025 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#include "test/video_frame_matcher.h"

#include <cstdint>

#include "api/video/i420_buffer.h"
#include "api/video/video_frame.h"
#include "test/gmock.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

constexpr int kWidth = 4;
constexpr int kHeight = 4;
constexpr int kChromaWidth = 2;
constexpr int kChromaHeight = 2;
constexpr int kStrideY = kWidth;
constexpr int kStrideU = kChromaWidth;
constexpr int kStrideV = kChromaWidth;

// An arbitrary 4x4 raw YUV420 frame.
constexpr uint8_t kFrameYContent[kWidth * kHeight] = {
    12,  5,   7,   11,  //
    159, 15,  11,  0,   //
    4,   240, 131, 59,  //
    61,  87,  11,  0    //
};
constexpr uint8_t kFrameUContent[kChromaWidth * kChromaHeight] = {
    248, 184,  //
    139, 229   //
};
constexpr uint8_t kFrameVContent[kChromaWidth * kChromaHeight] = {
    32, 69,  //
    7, 193   //
};

VideoFrame CreateTestFrameWithData() {
  return VideoFrame::Builder()
      .set_video_frame_buffer(
          I420Buffer::Copy(kWidth, kHeight, kFrameYContent, kStrideY,
                           kFrameUContent, kStrideU, kFrameVContent, kStrideV))
      .set_rtp_timestamp(0)
      .build();
}

TEST(PixelValuesEqualMatcherTest, ExpectedEqualActualTest) {
  EXPECT_THAT(CreateTestFrameWithData(),
              PixelValuesEqual(CreateTestFrameWithData()));
}

TEST(PixelValuesEqualMatcherTest, ExpectedYNotEqualActualYTest) {
  constexpr uint8_t kFrameWrongYContent[kWidth * kHeight] = {
      12, 5, 7, 11, 159, 15, 12, 0, 4, 240, 131, 59, 61, 87, 11, 0};
  VideoFrame actual_frame =
      VideoFrame::Builder()
          .set_video_frame_buffer(I420Buffer::Copy(
              kWidth, kHeight, kFrameWrongYContent, kWidth, kFrameUContent,
              kChromaWidth, kFrameVContent, kChromaWidth))
          .set_rtp_timestamp(0)
          .build();
  EXPECT_THAT(actual_frame, Not(PixelValuesEqual(CreateTestFrameWithData())));
}

TEST(PixelValuesEqualMatcherTest, ExpectedUNotEqualActualUTest) {
  constexpr uint8_t kFrameWrongUContent[kChromaWidth * kChromaHeight] = {12, 5,
                                                                         7, 11};
  VideoFrame actual_frame =
      VideoFrame::Builder()
          .set_video_frame_buffer(I420Buffer::Copy(
              kWidth, kHeight, kFrameYContent, kWidth, kFrameWrongUContent,
              kChromaWidth, kFrameVContent, kChromaWidth))
          .set_rtp_timestamp(0)
          .build();
  EXPECT_THAT(actual_frame, Not(PixelValuesEqual(CreateTestFrameWithData())));
}

TEST(PixelValuesEqualMatcherTest, ExpectedVNotEqualActualVTest) {
  constexpr uint8_t kFrameWrongVContent[kChromaWidth * kChromaHeight] = {12, 5,
                                                                         7, 11};
  VideoFrame actual_frame =
      VideoFrame::Builder()
          .set_video_frame_buffer(I420Buffer::Copy(
              kWidth, kHeight, kFrameYContent, kWidth, kFrameUContent,
              kChromaWidth, kFrameWrongVContent, kChromaWidth))
          .set_rtp_timestamp(0)
          .build();
  EXPECT_THAT(actual_frame, Not(PixelValuesEqual(CreateTestFrameWithData())));
}

}  // namespace
}  // namespace webrtc
