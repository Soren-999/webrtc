/*
 *  Copyright (c) 2024 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_coding/codecs/opus/e2e_latency_header.h"

#include <vector>

#include "test/gtest.h"

namespace webrtc {
namespace {

TEST(E2ELatencyHeaderTest, AppendAndParsePing) {
  E2ELatencyHeader header;
  header.capture_timestamp_ms = 123456789;

  Buffer payload;
  payload.SetData(std::vector<uint8_t>{1, 2, 3});
  header.AppendTo(payload);

  auto parsed = E2ELatencyHeader::Parse(payload);
  ASSERT_TRUE(parsed.has_value());
  EXPECT_EQ(parsed->capture_timestamp_ms, header.capture_timestamp_ms);
  EXPECT_FALSE(parsed->receiver_delay_ms.has_value());
}

TEST(E2ELatencyHeaderTest, AppendAndParsePong) {
  E2ELatencyHeader header;
  header.capture_timestamp_ms = 123456789;
  header.receiver_delay_ms = 500;

  Buffer payload;
  payload.SetData(std::vector<uint8_t>{1, 2, 3});
  header.AppendTo(payload);

  auto parsed = E2ELatencyHeader::Parse(payload);
  ASSERT_TRUE(parsed.has_value());
  EXPECT_EQ(parsed->capture_timestamp_ms, header.capture_timestamp_ms);
  ASSERT_TRUE(parsed->receiver_delay_ms.has_value());
  EXPECT_EQ(*parsed->receiver_delay_ms, *header.receiver_delay_ms);
}

TEST(E2ELatencyHeaderTest, ParseInvalidPayload) {
  std::vector<uint8_t> payload = {1, 2, 3};
  auto parsed = E2ELatencyHeader::Parse(payload);
  EXPECT_FALSE(parsed.has_value());
}

TEST(E2ELatencyHeaderTest, ParseEmptyPayload) {
  std::vector<uint8_t> payload;
  auto parsed = E2ELatencyHeader::Parse(payload);
  EXPECT_FALSE(parsed.has_value());
}

}  // namespace
}  // namespace webrtc
