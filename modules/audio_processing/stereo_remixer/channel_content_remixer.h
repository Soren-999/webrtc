/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef MODULES_AUDIO_PROCESSING_STEREO_REMIXER_CHANNEL_CONTENT_REMIXER_H_
#define MODULES_AUDIO_PROCESSING_STEREO_REMIXER_CHANNEL_CONTENT_REMIXER_H_

#include "api/array_view.h"

namespace webrtc {

enum class StereoMixingVariant {
  kUseBothChannels,
  kUseChannel0,
  kUseChannel1,
  kUseAverage
};

class ChannelContentRemixer {
 public:
  explicit ChannelContentRemixer(size_t num_samples_per_channel);

  ChannelContentRemixer(const ChannelContentRemixer&) = delete;
  ChannelContentRemixer& operator=(const ChannelContentRemixer&) = delete;

  void Mix(size_t num_output_channels,
           StereoMixingVariant mixing_variant,
           ArrayView<float> channel0,
           ArrayView<float> channel1);

 private:
  const float one_by_num_samples_per_channel_;
  StereoMixingVariant previous_mixing_variant_;

  void CopyChannelContent(ArrayView<const float> source,
                          ArrayView<float> destination) const;

  void StoreChannelAverageIntoBothChannels(ArrayView<float> channel0,
                                           ArrayView<float> channel1) const;

  void CrossFadeFromSingleChannelToSingleChannel(
      ArrayView<const float> crossfade_from,
      ArrayView<const float> crossfade_to,
      ArrayView<float> destination) const;

  void CrossFadeFromSingleChannelContentToAverage(
      ArrayView<const float> crossfade_from,
      ArrayView<float> channel0,
      ArrayView<float> channel1) const;
  void CrossFadeFromAverageToSingleChannelContent(
      ArrayView<const float> crossfade_to,
      ArrayView<float> channel0,
      ArrayView<float> channel1) const;

  void CrossFadeFromAverageToBothChannels(ArrayView<float> channel0,
                                          ArrayView<float> channel1) const;

  void CrossFadeFromBothChannelsToAverage(ArrayView<float> channel0,
                                          ArrayView<float> channel1) const;

  void CrossFadeFromAverageInToChannel0(ArrayView<const float> crossfade_to,
                                        ArrayView<float> channel0,
                                        ArrayView<float> channel1) const;

  void CrossFadeChannel0ToAverage(ArrayView<const float> crossfade_from,
                                  ArrayView<float> channel0,
                                  ArrayView<const float> channel1) const;

  void StoreChannelAverageIntoChannel0(ArrayView<float> channel0,
                                       ArrayView<const float> channel1) const;
};

}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_STEREO_REMIXER_CHANNEL_CONTENT_REMIXER_H_
