/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "modules/audio_processing/capture_mixer/remixing_logic.h"

#include <array>
#include <tuple>

#include "modules/audio_processing/capture_mixer/channel_content_remixer.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

constexpr int kInactiveThreshold = 101;
constexpr int kActiveThreshold = 99;
constexpr int kSilentChannelsModeExitFrames = 501;
constexpr int kSaturatedChannelsModeExitFrames = 301;
constexpr int kImbalancedChannelsModeExitFrames = 301;

TEST(RemixingLogicTest, InitialState) {
  RemixingLogic logic;
  std::array<float, 2> average_energies = {1.0f, 1.0f};
  std::array<int, 2> num_frames_since_activity = {0, 0};
  std::array<float, 2> saturation_factors = {1.0f, 1.0f};
  // The initial mixing is kUseAverage, but since both channels are active and
  // balanced, it will switch to kUseBothChannels.
  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      StereoMixingVariant::kUseBothChannels);
}

TEST(RemixingLogicTest, InactiveChannels) {
  RemixingLogic logic;
  std::array<float, 2> average_energies = {1.0f, 1.0f};
  std::array<int, 2> num_frames_since_activity = {kInactiveThreshold,
                                                  kInactiveThreshold};
  std::array<float, 2> saturation_factors = {1.0f, 1.0f};
  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      StereoMixingVariant::kUseAverage);
}

class RemixingLogicParamTest : public ::testing::TestWithParam<int> {
 protected:
  int AffectedChannel() const { return GetParam(); }
  int OtherChannel() const { return 1 - GetParam(); }
};

INSTANTIATE_TEST_SUITE_P(ChannelPermutations,
                         RemixingLogicParamTest,
                         ::testing::Values(0, 1));

TEST_P(RemixingLogicParamTest, OneChannelSilent) {
  RemixingLogic logic;
  std::array<float, 2> average_energies = {1.0f, 1.0f};
  std::array<int, 2> num_frames_since_activity;
  num_frames_since_activity[AffectedChannel()] = kInactiveThreshold;
  num_frames_since_activity[OtherChannel()] = kActiveThreshold;
  std::array<float, 2> saturation_factors = {1.0f, 1.0f};

  // Enters kSilentChannel mode, uses kUseAverage.
  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      StereoMixingVariant::kUseAverage);

  // Stays in kSilentChannel mode.
  num_frames_since_activity[AffectedChannel()] = kActiveThreshold;
  for (int i = 0; i < kSilentChannelsModeExitFrames - 1; ++i) {
    EXPECT_EQ(
        logic.SelectStereoChannelMixing(
            average_energies, num_frames_since_activity, saturation_factors),
        StereoMixingVariant::kUseAverage);
  }

  // Exits kSilentChannel mode.
  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      StereoMixingVariant::kUseBothChannels);
}

TEST_P(RemixingLogicParamTest, LargelyImbalancedChannels) {
  RemixingLogic logic;
  std::array<float, 2> average_energies;
  average_energies[AffectedChannel()] = 17.0f;
  average_energies[OtherChannel()] = 1.0f;
  std::array<int, 2> num_frames_since_activity = {kActiveThreshold,
                                                  kActiveThreshold};
  std::array<float, 2> saturation_factors = {1.0f, 1.0f};

  const auto expected_variant = AffectedChannel() == 0
                                    ? StereoMixingVariant::kUseChannel0
                                    : StereoMixingVariant::kUseChannel1;

  // Enters kImbalancedChannels mode, uses louder channel.
  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      expected_variant);

  // Stays in kImbalancedChannels mode.
  average_energies[AffectedChannel()] = 1.0f;
  for (int i = 0; i < kImbalancedChannelsModeExitFrames - 1; ++i) {
    EXPECT_EQ(
        logic.SelectStereoChannelMixing(
            average_energies, num_frames_since_activity, saturation_factors),
        expected_variant);
  }

  // Exits kImbalancedChannels mode.
  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      StereoMixingVariant::kUseBothChannels);
}

TEST_P(RemixingLogicParamTest, ModeratelyImbalancedAndSaturated) {
  RemixingLogic logic;
  std::array<float, 2> average_energies;
  average_energies[AffectedChannel()] = 5.0f;
  average_energies[OtherChannel()] = 1.0f;
  std::array<int, 2> num_frames_since_activity = {kActiveThreshold,
                                                  kActiveThreshold};
  std::array<float, 2> saturation_factors;
  saturation_factors[AffectedChannel()] = 3.0f;
  saturation_factors[OtherChannel()] = 1.0f;

  const auto expected_variant = AffectedChannel() == 0
                                    ? StereoMixingVariant::kUseChannel1
                                    : StereoMixingVariant::kUseChannel0;

  // Enters kSaturatedChannel mode, uses less saturated channel.
  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      expected_variant);

  // Stays in kSaturatedChannel mode.
  average_energies = {1.0f, 1.0f};
  saturation_factors = {1.0f, 1.0f};
  for (int i = 0; i < kSaturatedChannelsModeExitFrames - 1; ++i) {
    EXPECT_EQ(
        logic.SelectStereoChannelMixing(
            average_energies, num_frames_since_activity, saturation_factors),
        expected_variant);
  }

  // Exits kSaturatedChannel mode.
  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      StereoMixingVariant::kUseBothChannels);
}

TEST_P(RemixingLogicParamTest, PrecedenceSilentOverImbalanced) {
  RemixingLogic logic;
  std::array<float, 2> average_energies;
  average_energies[AffectedChannel()] = 17.0f;
  average_energies[OtherChannel()] = 1.0f;
  std::array<int, 2> num_frames_since_activity;
  num_frames_since_activity[AffectedChannel()] = kInactiveThreshold;
  num_frames_since_activity[OtherChannel()] = kActiveThreshold;
  std::array<float, 2> saturation_factors = {1.0f, 1.0f};

  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      StereoMixingVariant::kUseAverage);
}

TEST_P(RemixingLogicParamTest, PrecedenceImbalancedAndSaturated) {
  RemixingLogic logic;
  std::array<float, 2> average_energies;
  average_energies[AffectedChannel()] = 17.0f;
  average_energies[OtherChannel()] = 1.0f;
  std::array<int, 2> num_frames_since_activity = {kActiveThreshold,
                                                  kActiveThreshold};
  std::array<float, 2> saturation_factors;
  saturation_factors[AffectedChannel()] = 3.0f;
  saturation_factors[OtherChannel()] = 1.0f;

  const auto expected_variant = AffectedChannel() == 0
                                    ? StereoMixingVariant::kUseChannel0
                                    : StereoMixingVariant::kUseChannel1;

  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      expected_variant);
}

TEST(RemixingLogicTest, BalancedActiveNotSaturated) {
  RemixingLogic logic;
  std::array<float, 2> average_energies = {1.0f, 1.0f};
  std::array<int, 2> num_frames_since_activity = {kActiveThreshold,
                                                  kActiveThreshold};
  std::array<float, 2> saturation_factors = {1.0f, 1.0f};

  EXPECT_EQ(
      logic.SelectStereoChannelMixing(
          average_energies, num_frames_since_activity, saturation_factors),
      StereoMixingVariant::kUseBothChannels);
}

}  // namespace
}  // namespace webrtc
