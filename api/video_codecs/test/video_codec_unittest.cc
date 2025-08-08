/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/video_codecs/video_codec.h"

#include <cstddef>
#include <optional>
#include <vector>

#include "api/video/video_codec_type.h"
#include "api/video_codecs/sdp_video_format.h"
#include "test/gtest.h"

namespace webrtc {

namespace {

VideoCodec CreateVideoCodecForMixedCodec(
    std::optional<VideoCodecType> codec_type,
    std::vector<std::optional<SdpVideoFormat>> formats) {
  VideoCodec codec;
  if (codec_type) {
    codec.codecType = *codec_type;
  }
  codec.numberOfSimulcastStreams = static_cast<unsigned char>(formats.size());
  for (size_t i = 0; i < formats.size(); ++i) {
    codec.simulcastStream[i].format = formats[i];
  }
  return codec;
}

}  // namespace

TEST(VideoCodecTest, TestIsMixedCodec) {
  VideoCodec codec;

  // Non mixed-codec cases
  codec = CreateVideoCodecForMixedCodec(std::nullopt, {});
  EXPECT_FALSE(codec.IsMixedCodec());

  codec = CreateVideoCodecForMixedCodec(std::nullopt, {SdpVideoFormat::VP8()});
  EXPECT_FALSE(codec.IsMixedCodec());

  codec = CreateVideoCodecForMixedCodec(
      std::nullopt, {SdpVideoFormat::VP8(), SdpVideoFormat::VP8()});
  EXPECT_FALSE(codec.IsMixedCodec());

  codec = CreateVideoCodecForMixedCodec(
      std::nullopt,
      {SdpVideoFormat::VP8(), SdpVideoFormat::VP8(), SdpVideoFormat::VP8()});
  EXPECT_FALSE(codec.IsMixedCodec());

  // Mixed-codec cases
  codec = CreateVideoCodecForMixedCodec(
      std::nullopt, {SdpVideoFormat::VP8(), SdpVideoFormat::VP9Profile0()});
  EXPECT_TRUE(codec.IsMixedCodec());

  codec = CreateVideoCodecForMixedCodec(
      std::nullopt,
      {SdpVideoFormat::VP9Profile0(), SdpVideoFormat::VP9Profile1()});
  EXPECT_TRUE(codec.IsMixedCodec());

  codec = CreateVideoCodecForMixedCodec(
      std::nullopt,
      {SdpVideoFormat::VP9Profile0(), SdpVideoFormat::VP9Profile1(),
       SdpVideoFormat::VP9Profile0()});
  EXPECT_TRUE(codec.IsMixedCodec());

  // Fallback to the codecType if no format is specified.
  codec = CreateVideoCodecForMixedCodec(kVideoCodecVP8,
                                        {std::nullopt, std::nullopt});
  EXPECT_FALSE(codec.IsMixedCodec());

  codec = CreateVideoCodecForMixedCodec(kVideoCodecVP8,
                                        {SdpVideoFormat::VP8(), std::nullopt});
  EXPECT_FALSE(codec.IsMixedCodec());

  codec = CreateVideoCodecForMixedCodec(kVideoCodecVP9,
                                        {SdpVideoFormat::VP8(), std::nullopt});
  EXPECT_TRUE(codec.IsMixedCodec());

  // When the codecType is VP9, the fallback format will be VP9Profile0.
  codec = CreateVideoCodecForMixedCodec(
      kVideoCodecVP9, {SdpVideoFormat::VP9Profile0(), std::nullopt});
  EXPECT_FALSE(codec.IsMixedCodec());

  codec = CreateVideoCodecForMixedCodec(
      kVideoCodecVP9, {SdpVideoFormat::VP9Profile1(), std::nullopt});
  EXPECT_TRUE(codec.IsMixedCodec());
}

}  // namespace webrtc
