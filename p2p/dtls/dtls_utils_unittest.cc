/*
 *  Copyright 2024 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "p2p/dtls/dtls_utils.h"

#include <cstdint>
#include <optional>
#include <vector>

#include "test/gtest.h"

namespace webrtc {

TEST(DtlsUtils, GetDtls12EpochAndSequenceNumber) {
  std::vector<uint8_t> packet = {
      0x16, 0xfe, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
      0x00, 0x00, 0x00, 0x0c, 0x0e, 0x00, 0x00, 0x00, 0x00,
      0xac, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,  // Server hello done.
  };
  std::optional<uint32_t> epoch_and_seq = GetDtlsEpochAndSequenceNumber(packet);
  EXPECT_EQ(epoch_and_seq, 0);
}

TEST(DtlsUtils, GetDtls13EpochAndSequenceNumber) {
  // DTLS 1.3 encrypted data, captured with Wireshark. This is a single
  // encrypted record which can not be parsed and should be skipped.
  std::vector<uint8_t> packet = {
      0x2f, 0x5b, 0x4c, 0x00, 0x23, 0x47, 0xab, 0xe7, 0x90, 0x96,
      0xc0, 0xac, 0x2f, 0x25, 0x40, 0x35, 0x35, 0xa3, 0x81, 0x50,
      0x0c, 0x38, 0x0a, 0xf6, 0xd4, 0xd5, 0x7d, 0xbe, 0x9a, 0xa3,
      0xcb, 0xcb, 0x67, 0xb0, 0x77, 0x79, 0x8b, 0x48, 0x60, 0xf8,
  };

  std::optional<uint32_t> epoch_and_seq = GetDtlsEpochAndSequenceNumber(packet);
  EXPECT_EQ(epoch_and_seq, std::nullopt);
}

}  // namespace webrtc
