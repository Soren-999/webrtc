/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "net/dcsctp/packet/parameter/port_elision_acceptable_parameter.h"

#include <cstdint>
#include <vector>

#include "net/dcsctp/testing/testing_macros.h"
#include "test/gmock.h"
#include "test/gtest.h"

namespace dcsctp {
namespace {
using ::testing::ElementsAre;

TEST(PortElisionAcceptableParameterTest, SerializeAndDeserialize) {
  PortElisionAcceptableParameter parameter;

  std::vector<uint8_t> serialized;
  parameter.SerializeTo(serialized);

  EXPECT_THAT(serialized, ElementsAre(0x80, 0x09, 0x00, 0x04));

  ASSERT_HAS_VALUE_AND_ASSIGN(
      PortElisionAcceptableParameter deserialized,
      PortElisionAcceptableParameter::Parse(serialized));
  (void)deserialized;
}

TEST(PortElisionAcceptableParameterTest, FailToDeserializeShort) {
  std::vector<uint8_t> invalid = {0x80, 0x09, 0x00};
  EXPECT_FALSE(PortElisionAcceptableParameter::Parse(invalid).has_value());
}

TEST(PortElisionAcceptableParameterTest, HasToString) {
  PortElisionAcceptableParameter parameter;
  EXPECT_EQ(parameter.ToString(), "Port Elision Acceptable");
}

}  // namespace
}  // namespace dcsctp
