/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <stddef.h>
#include <stdint.h>

#include <string>

#include "absl/strings/string_view.h"
#include "pc/simulcast_sdp_serializer.h"
#include "test/fuzzers/fuzz_data_helper.h"

namespace webrtc {
void FuzzOneInput(FuzzDataHelper fuzz_data) {
  // A simulcast description in SDP is relatively small (typically <100 bytes).
  // Restricting the fuzzer input size to 1024 bytes is still plenty.
  if (fuzz_data.size() > 1024) {
    return;
  }
  std::string message(fuzz_data.ReadString());
  SimulcastSdpSerializer deserializer;
  deserializer.DeserializeSimulcastDescription(message);
}
}  // namespace webrtc
