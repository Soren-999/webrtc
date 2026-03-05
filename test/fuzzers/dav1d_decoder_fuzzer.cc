/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/environment/environment.h"
#include "api/environment/environment_factory.h"
#include "modules/video_coding/codecs/av1/dav1d_decoder.h"
#include "test/fuzzers/video_decoder_fuzzer.h"

namespace webrtc {

void FuzzOneInput(const uint8_t* data, size_t size) {
  Environment env = CreateEnvironment();
  std::unique_ptr<VideoDecoder> decoder = CreateDav1dDecoder(env);
  FuzzDecoderWithInput(*decoder.get(), data, size);
}

}  // namespace webrtc
