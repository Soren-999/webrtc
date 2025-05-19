/*
 *  Copyright 2018 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_processing/include/audio_frame_view.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <memory>

#include "api/audio/audio_processing.h"
#include "api/audio/audio_view.h"
#include "common_audio/channel_buffer.h"
#include "modules/audio_processing/audio_buffer.h"
#include "test/gtest.h"

namespace webrtc {
TEST(AudioFrameTest, ConstructFromAudioBuffer) {
  constexpr int kSampleRateHz = 48000;
  constexpr int kNumChannels = 2;
  constexpr float kFloatConstant = 1272.f;
  constexpr float kIntConstant = 17252;
  const StreamConfig stream_config(kSampleRateHz, kNumChannels);
  AudioBuffer buffer(
      stream_config.sample_rate_hz(), stream_config.num_channels(),
      stream_config.sample_rate_hz(), stream_config.num_channels(),
      stream_config.sample_rate_hz(), stream_config.num_channels());

  AudioFrameView<float> non_const_view(buffer.channels(), buffer.num_channels(),
                                       buffer.num_frames());
  // Modification is allowed.
  non_const_view.channel(0)[0] = kFloatConstant;
  EXPECT_EQ(buffer.channels()[0][0], kFloatConstant);

  AudioFrameView<const float> const_view(
      buffer.channels(), buffer.num_channels(), buffer.num_frames());
  // Modification is not allowed.
  // const_view.channel(0)[0] = kFloatConstant;

  // Assignment is allowed.
  AudioFrameView<const float> other_const_view = non_const_view;
  static_cast<void>(other_const_view);

  // But not the other way. The following will fail:
  // non_const_view = other_const_view;

  AudioFrameView<float> non_const_float_view(
      buffer.channels(), buffer.num_channels(), buffer.num_frames());
  non_const_float_view.channel(0)[0] = kIntConstant;
  EXPECT_EQ(buffer.channels()[0][0], kIntConstant);
}

TEST(AudioFrameTest, ConstructFromChannelBuffer) {
  ChannelBuffer<float> buffer(480, 2);
  AudioFrameView<float> view(buffer.channels(), buffer.num_channels(),
                             buffer.num_frames());
  EXPECT_EQ(view.num_channels(), 2);
  EXPECT_EQ(view.samples_per_channel(), 480);
}

TEST(AudioFrameTest, ConstructFromPaddedBuffer) {
  const size_t num_channels = 4;
  const size_t samples_per_ch = 441;
  const size_t channel_width = 444;
  std::array<float, channel_width * num_channels> aligned_buffer;
  float* channels[num_channels] = {
      &aligned_buffer[channel_width * 0], &aligned_buffer[channel_width * 1],
      &aligned_buffer[channel_width * 2], &aligned_buffer[channel_width * 3]};
  AudioFrameView<float> frame_view(channels, num_channels, samples_per_ch);
  auto view = frame_view.view();
  EXPECT_NE(view.padding_samples(), 0u);
  for (size_t ch = 0u; ch < num_channels; ++ch) {
    auto channel = view[ch];
    EXPECT_EQ(channel.size(), samples_per_ch);
    EXPECT_EQ(channel.data(), channels[ch]);
  }
}

// Same as `ConstructFromPaddedBuffer` but with the channel
// pointers ordered backwards. This is an unexpected case
// but non dcheck builds should default to using one channel
// while dchecked builds should crash.
TEST(AudioFrameDeathTest, ConstructFromBackwardsOrderChannels) {
  const size_t num_channels = 4;
  const size_t samples_per_ch = 441;
  const size_t channel_width = 444;
  std::array<float, channel_width * num_channels> aligned_buffer;
  float* channels[num_channels] = {
      &aligned_buffer[channel_width * 3], &aligned_buffer[channel_width * 2],
      &aligned_buffer[channel_width * 1], &aligned_buffer[channel_width * 0]};

#if RTC_DCHECK_IS_ON && GTEST_HAS_DEATH_TEST && !defined(WEBRTC_ANDROID)
  EXPECT_DEATH(
      AudioFrameView<float> frame_view(channels, num_channels, samples_per_ch),
      "");
#else
  AudioFrameView<float> frame_view(channels, num_channels, samples_per_ch);
  // Since the channels weren't provided in increasing order, the view
  // will default down to one channel.
  ASSERT_EQ(frame_view.num_channels(), 1);
  EXPECT_EQ(frame_view.view().padding_samples(), 0u);
  EXPECT_EQ(frame_view[0].data(), channels[0]);
#endif
}

// Pass channel pointers to AudioFrameView that have been
// allocated separately (i.e. channels are not mapped into
// the same memory allocation).
TEST(AudioFrameDeathTest, ConstructFromNonCoAllocatedChannels) {
  const size_t num_channels = 4;
  const size_t samples_per_ch = 441;
  std::unique_ptr<float[]> ch1(new float[samples_per_ch]);
  std::unique_ptr<float[]> ch2(new float[samples_per_ch]);
  // To ensure that at least some of the allocations are guaranteed
  // to not be allocated back to back (so that we can avoid
  // the test becoming flaky), we allocate 2x the number of samples
  // for these to channels.
  std::unique_ptr<float[]> ch3(new float[samples_per_ch * 2]);
  std::unique_ptr<float[]> ch4(new float[samples_per_ch * 2]);
  float* channels[num_channels] = {ch1.get(), ch2.get(), ch3.get(), ch4.get()};

  // To make sure we don't trigger the `is_sorted()` check inside
  // AudioFrameView, which is tested in `ConstructFromBackwardsOrderChannels`,
  // we'll sort the channel array before continuing.
  std::sort(&channels[0], &channels[num_channels]);

#if RTC_DCHECK_IS_ON && GTEST_HAS_DEATH_TEST && !defined(WEBRTC_ANDROID)
  EXPECT_DEATH(
      AudioFrameView<float> frame_view(channels, num_channels, samples_per_ch),
      "");
#else
  AudioFrameView<float> frame_view(channels, num_channels, samples_per_ch);
  auto view = frame_view.view();
  EXPECT_NE(view.num_channels(), num_channels);

  for (size_t ch = 0u; ch < view.num_channels(); ++ch) {
    auto channel = view[ch];
    EXPECT_EQ(channel.size(), samples_per_ch);
    EXPECT_EQ(channel.data(), channels[ch]);
  }
#endif
}

TEST(AudioFrameDeathTest, ConstructFromInconsistentPadding) {
  // Provide a list of channels where the channels aren't equally far apart.
  const size_t num_channels = 4;
  const size_t samples_per_ch = 441;
  const size_t channel_width = 444;
  std::array<float, (channel_width * num_channels) + 1> buffer;
  float* channels[num_channels] = {
      &buffer[channel_width * 0], &buffer[channel_width * 1],
      &buffer[channel_width * 2], &buffer[channel_width * 3]};
  // Shift the last two channels off by one more sample, making the padding
  // uneven across all the channels.
  channels[2] = channels[2] + 1;
  channels[3] = channels[3] + 1;
#if RTC_DCHECK_IS_ON && GTEST_HAS_DEATH_TEST && !defined(WEBRTC_ANDROID)
  EXPECT_DEATH(
      AudioFrameView<float> frame_view(channels, num_channels, samples_per_ch),
      "");
#else
  AudioFrameView<float> frame_view(channels, num_channels, samples_per_ch);
  auto view = frame_view.view();
  EXPECT_NE(view.padding_samples(), 0u);
  // The view should not be 4 but only contain the first 2 channels.
  EXPECT_EQ(view.num_channels(), 2u);
  for (size_t ch = 0u; ch < view.num_channels(); ++ch) {
    auto channel = view[ch];
    EXPECT_EQ(channel.size(), samples_per_ch);
    EXPECT_EQ(channel.data(), channels[ch]);
  }
#endif
}

TEST(AudioFrameTest, ToDeinterleavedView) {
  ChannelBuffer<float> buffer(480, 2);
  AudioFrameView<float> view(buffer.channels(), buffer.num_channels(),
                             buffer.num_frames());

  DeinterleavedView<float> non_const_view = view.view();
  DeinterleavedView<const float> const_view =
      static_cast<const AudioFrameView<float>&>(view).view();

  ASSERT_EQ(non_const_view.num_channels(), 2u);
  ASSERT_EQ(const_view.num_channels(), 2u);
  for (size_t i = 0; i < non_const_view.num_channels(); ++i) {
    EXPECT_EQ(non_const_view[i].data(), const_view[i].data());
    EXPECT_EQ(non_const_view[i].data(), view.channel(i).data());
  }
}

TEST(AudioFrameTest, FromDeinterleavedView) {
  std::array<float, 480 * 2> buffer;
  DeinterleavedView<float> view(buffer.data(), buffer.size() / 2u, 2u);
  AudioFrameView<float> frame_view(view);
  EXPECT_EQ(static_cast<size_t>(frame_view.num_channels()),
            view.num_channels());
  EXPECT_EQ(frame_view[0], view[0]);
  EXPECT_EQ(frame_view[1], view[1]);
}

}  // namespace webrtc
