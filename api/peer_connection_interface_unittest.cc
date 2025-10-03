/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
// Tests for functions solely defined in the PeerConnectionInterface.

#include "api/peer_connection_interface.h"

#include "absl/strings/str_cat.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

TEST(IceConnectionState, Stringify) {
  PeerConnectionInterface::IceConnectionState state =
      PeerConnectionInterface::kIceConnectionClosed;
  EXPECT_EQ(PeerConnectionInterface::AsString(state), "closed");
  // AbslStringify does not work on enums; enum class is required.
  // This is documentation of the state.
  EXPECT_EQ(absl::StrCat(state), "6");
  EXPECT_EQ(absl::StrFormat("%v", state), "6");
}

}  // namespace
}  // namespace webrtc
