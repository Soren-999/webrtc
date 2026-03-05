/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef TEST_FUZZERS_VIDEO_DECODER_FUZZER_H_
#define TEST_FUZZERS_VIDEO_DECODER_FUZZER_H_

#include <algorithm>

#include "api/video/encoded_image.h"
#include "api/video_codecs/video_decoder.h"
#include "test/fuzzers/fuzz_data_helper.h"

namespace webrtc {
class NullDecodedImageImageCallback : public DecodedImageCallback {
  int32_t Decoded(VideoFrame& decodedImage) override { return 0; }
};

void FuzzDecoderWithInput(VideoDecoder& decoder,
                          const uint8_t* data,
                          size_t size) {
  if (size > 10000) {
    return;
  }

  test::FuzzDataHelper helper(webrtc::MakeArrayView(data, size));
  NullDecodedImageImageCallback null_cb;
  decoder.RegisterDecodeCompleteCallback(&null_cb);

  while (helper.BytesLeft() > 0) {
    int action = helper.ReadOrDefaultValue<uint8_t>(0) % 100;

    if (action == 0) {
      VideoDecoder::Settings settings;
      settings.set_buffer_pool_size(helper.ReadOrDefaultValue<int>(0));
      settings.set_max_render_resolution(
          RenderResolution(helper.ReadOrDefaultValue<int>(0),
                           helper.ReadOrDefaultValue<int>(0)));
      settings.set_number_of_cores(
          std::max(helper.ReadOrDefaultValue<int>(0), 1));
      settings.set_codec_type(
          static_cast<VideoCodecType>(helper.ReadOrDefaultValue<uint8_t>(0)));
      decoder.Configure(settings);
      continue;
    }

    EncodedImage image;
    ArrayView<const uint8_t> fuzz_buffer =
        helper.ReadByteArray(helper.ReadOrDefaultValue<uint16_t>(0) % 1000);
    if (!fuzz_buffer.empty()) {
      auto buffer =
          EncodedImageBuffer::Create(fuzz_buffer.data(), fuzz_buffer.size());
      image.SetEncodedData(buffer);
      decoder.Decode(image, helper.ReadOrDefaultValue<int64_t>(0));
    }
  }
}

}  // namespace webrtc

#endif  // TEST_FUZZERS_VIDEO_DECODER_FUZZER_H_
