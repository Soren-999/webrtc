/*
 *  Copyright (c) 2019 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/audio_codecs/opus/audio_encoder_multi_channel_opus.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "api/audio_codecs/audio_encoder.h"
#include "api/audio_codecs/audio_format.h"
#include "media/base/media_constants.h"
#include "test/gmock.h"
#include "test/gtest.h"

namespace webrtc {
using ::testing::NiceMock;
using ::testing::Return;

namespace {
constexpr int kOpusPayloadType = 120;
}  // namespace

TEST(AudioEncoderMultiOpusTest, CheckConfigValidity) {
  {
    const SdpAudioFormat sdp_format(kMultiOpusCodecName, 48000, 2,
                                    {{kCodecParamChannelMapping, "3,0"},
                                     {kCodecParamCoupledStreams, "1"},
                                     {kCodecParamNumStreams, "2"}});
    const std::optional<AudioEncoderMultiChannelOpus::Config> encoder_config =
        AudioEncoderMultiChannelOpus::SdpToConfig(sdp_format);

    // Maps input channel 0 to coded channel 3, which doesn't exist.
    EXPECT_FALSE(encoder_config.has_value());
  }

  {
    const SdpAudioFormat sdp_format(kMultiOpusCodecName, 48000, 2,
                                    {{kCodecParamChannelMapping, "0"},
                                     {kCodecParamCoupledStreams, "1"},
                                     {kCodecParamNumStreams, "2"}});
    const std::optional<AudioEncoderMultiChannelOpus::Config> encoder_config =
        AudioEncoderMultiChannelOpus::SdpToConfig(sdp_format);

    // The mapping is too short.
    EXPECT_FALSE(encoder_config.has_value());
  }
  {
    const SdpAudioFormat sdp_format(kMultiOpusCodecName, 48000, 3,
                                    {{kCodecParamChannelMapping, "0,0,0"},
                                     {kCodecParamCoupledStreams, "0"},
                                     {kCodecParamNumStreams, "1"}});
    const std::optional<AudioEncoderMultiChannelOpus::Config> encoder_config =
        AudioEncoderMultiChannelOpus::SdpToConfig(sdp_format);

    // Coded channel 0 comes from both input channels 0, 1 and 2.
    EXPECT_FALSE(encoder_config.has_value());
  }
  {
    const SdpAudioFormat sdp_format(kMultiOpusCodecName, 48000, 3,
                                    {{kCodecParamChannelMapping, "0,255,255"},
                                     {kCodecParamCoupledStreams, "0"},
                                     {kCodecParamNumStreams, "1"}});
    const std::optional<AudioEncoderMultiChannelOpus::Config> encoder_config =
        AudioEncoderMultiChannelOpus::SdpToConfig(sdp_format);
    ASSERT_TRUE(encoder_config.has_value());

    // This is fine, because channels 1, 2 are set to be ignored.
    EXPECT_TRUE(encoder_config->IsOk());
  }
  {
    const SdpAudioFormat sdp_format(kMultiOpusCodecName, 48000, 3,
                                    {{kCodecParamChannelMapping, "0,255,255"},
                                     {kCodecParamCoupledStreams, "0"},
                                     {kCodecParamNumStreams, "2"}});
    const std::optional<AudioEncoderMultiChannelOpus::Config> encoder_config =
        AudioEncoderMultiChannelOpus::SdpToConfig(sdp_format);

    // This is NOT fine, because channels nothing says how coded channel 1
    // should be coded.
    EXPECT_FALSE(encoder_config.has_value());
  }
}

TEST(AudioEncoderMultiOpusTest, ConfigValuesAreParsedCorrectly) {
  SdpAudioFormat sdp_format({kMultiOpusCodecName,
                             48000,
                             6,
                             {{kCodecParamMinPTime, "10"},
                              {kCodecParamUseInbandFec, "1"},
                              {kCodecParamChannelMapping, "0,4,1,2,3,5"},
                              {kCodecParamNumStreams, "4"},
                              {kCodecParamCoupledStreams, "2"}}});
  const std::optional<AudioEncoderMultiChannelOpus::Config> encoder_config =
      AudioEncoderMultiChannelOpus::SdpToConfig(sdp_format);
  ASSERT_TRUE(encoder_config.has_value());

  EXPECT_EQ(encoder_config->coupled_streams, 2);
  EXPECT_EQ(encoder_config->num_streams, 4);
  EXPECT_THAT(
      encoder_config->channel_mapping,
      testing::ContainerEq(std::vector<unsigned char>({0, 4, 1, 2, 3, 5})));
}

TEST(AudioEncoderMultiOpusTest, CreateFromValidConfig) {
  {
    const SdpAudioFormat sdp_format(kMultiOpusCodecName, 48000, 3,
                                    {{kCodecParamChannelMapping, "0,255,255"},
                                     {kCodecParamCoupledStreams, "0"},
                                     {kCodecParamNumStreams, "2"}});
    const std::optional<AudioEncoderMultiChannelOpus::Config> encoder_config =
        AudioEncoderMultiChannelOpus::SdpToConfig(sdp_format);
    ASSERT_FALSE(encoder_config.has_value());
  }
  {
    const SdpAudioFormat sdp_format(kMultiOpusCodecName, 48000, 3,
                                    {{kCodecParamChannelMapping, "1,255,0"},
                                     {kCodecParamCoupledStreams, "1"},
                                     {kCodecParamNumStreams, "1"}});
    std::optional<AudioEncoderMultiChannelOpus::Config> encoder_config =
        AudioEncoderMultiChannelOpus::SdpToConfig(sdp_format);
    ASSERT_TRUE(encoder_config.has_value());

    EXPECT_THAT(encoder_config->channel_mapping,
                testing::ContainerEq(std::vector<unsigned char>({1, 255, 0})));

    EXPECT_TRUE(encoder_config->IsOk());

    const std::unique_ptr<AudioEncoder> opus_encoder =
        AudioEncoderMultiChannelOpus::MakeAudioEncoder(
            std::move(*encoder_config), kOpusPayloadType);

    // Creating an encoder from a valid config should work.
    EXPECT_TRUE(opus_encoder);
  }
}

TEST(AudioEncoderMultiOpusTest, AdvertisedCodecsCanBeCreated) {
  std::vector<AudioCodecSpec> specs;
  AudioEncoderMultiChannelOpus::AppendSupportedEncoders(&specs);

  EXPECT_FALSE(specs.empty());

  for (const AudioCodecSpec& spec : specs) {
    std::optional<AudioEncoderMultiChannelOpus::Config> encoder_config =
        AudioEncoderMultiChannelOpus::SdpToConfig(spec.format);
    ASSERT_TRUE(encoder_config.has_value());

    const std::unique_ptr<AudioEncoder> opus_encoder =
        AudioEncoderMultiChannelOpus::MakeAudioEncoder(
            std::move(*encoder_config), kOpusPayloadType);

    EXPECT_TRUE(opus_encoder);
  }
}

}  // namespace webrtc
