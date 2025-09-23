/*
 *  Copyright (c) 2017 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "test/fuzzers/fuzz_data_helper.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

#include "api/array_view.h"

namespace webrtc {
namespace test {

FuzzDataHelper::FuzzDataHelper(ArrayView<const uint8_t> data) : data_(data) {}

void FuzzDataHelper::Read(ArrayView<uint8_t> memory) {
  size_t bytes_left = BytesLeft();
  if (bytes_left >= memory.size()) {
    memcpy(memory.data(), data_.data() + data_ix_, memory.size());
    data_ix_ += memory.size();
  } else {
    if (bytes_left > 0) {
      memcpy(memory.data(), data_.data() + data_ix_, bytes_left);
      data_ix_ += bytes_left;
    }
    memset(memory.data() + bytes_left, 0, memory.size() - bytes_left);
  }
}

}  // namespace test
}  // namespace webrtc
