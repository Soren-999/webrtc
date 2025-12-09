/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "modules/audio_processing/capture_mixer/channel_content_remixer.h"

#include <algorithm>

#include "api/array_view.h"
#include "rtc_base/checks.h"

namespace webrtc {

ChannelContentRemixer::ChannelContentRemixer(size_t num_samples_per_channel)
    : one_by_num_samples_per_channel_(1.0f / num_samples_per_channel),
      previous_mixing_variant_(StereoMixingVariant::kUseAverage) {}

void ChannelContentRemixer::Mix(size_t num_output_channels,
                                StereoMixingVariant mixing_variant,
                                ArrayView<float> channel0,
                                ArrayView<float> channel1) {
  switch (mixing_variant) {
    case StereoMixingVariant::kUseBothChannels: {
      switch (previous_mixing_variant_) {
        case StereoMixingVariant::kUseBothChannels: {
          // Last frame: kUseBothChannels.
          // This frame: kUseBothChannels.

          // No remixing needed.
          break;
        }
        case StereoMixingVariant::kUseChannel0: {
          // Last frame: kUseChannel0.
          // This frame: kUseBothChannels.

          if (num_output_channels == 2) {
            // Crossfade channel 1 from using content in channel 0 to using
            // content in channel 1.
            CrossFadeFromSingleChannelToSingleChannel(
                /*crossfade_from=*/channel0,
                /*crossfade_to=*/channel1,
                /*destination=*/channel1);
          }
          break;
        }
        case StereoMixingVariant::kUseChannel1: {
          // Last frame: kUseChannel1.
          // This frame: kUseBothChannels.

          // Crossfade channel 0 from using content in channel 1 to using
          // content in channel 0.
          CrossFadeFromSingleChannelToSingleChannel(
              /*crossfade_from=*/channel1,
              /*crossfade_to=*/channel0,
              /*destination=*/channel0);

          break;
        }
        case StereoMixingVariant::kUseAverage: {
          // Last frame: kUseAverage.
          // This frame: kUseBothChannels.

          if (num_output_channels == 1) {
            // Crossfade channel0 from using the channel average to using
            // its original content.
            CrossFadeFromAverageInToChannel0(/*crossfade_to=*/channel0,
                                             channel0, channel1);
          } else {
            // Crossfade both channels from using the channel average to using
            // their original content.
            CrossFadeFromAverageToBothChannels(channel0, channel1);
          }
          break;
        }
      }
      break;
    }
    case StereoMixingVariant::kUseChannel0: {
      switch (previous_mixing_variant_) {
        case StereoMixingVariant::kUseBothChannels: {
          // Last frame: kUseBothChannels.
          // This frame: kUseChannel0.

          if (num_output_channels == 2) {
            // Crossfade channel 1 from using content in channel 1 to using
            // content in channel 0.
            CrossFadeFromSingleChannelToSingleChannel(
                /*crossfade_from=*/channel1,
                /*crossfade_to=*/channel0,
                /*destination=*/channel1);
          }
          break;
        }
        case StereoMixingVariant::kUseChannel0: {
          // Last frame: kUseChannel0.
          // This frame: kUseChannel0.

          if (num_output_channels == 2) {
            // Copy content of channel 0 into channel 1, no cross-fading needed.
            CopyChannelContent(/*source=*/channel0, /*destination=*/channel1);
          }
          break;
        }
        case StereoMixingVariant::kUseChannel1: {
          // Last frame: kUseChannel1.
          // This frame: kUseChannel0.

          // Crossfade channel 0 from using content in channel 1 to using
          // content in channel 0.
          CrossFadeFromSingleChannelToSingleChannel(
              /*crossfade_from=*/channel1,
              /*crossfade_to=*/channel0,
              /*destination=*/channel0);
          if (num_output_channels == 2) {
            // Crossfade channel 1 from using content in channel 1 to using
            // content in channel 0.
            CopyChannelContent(/*source=*/channel0,
                               /*destination=*/channel1);
          }
          break;
        }
        case StereoMixingVariant::kUseAverage: {
          // Last frame: kUseAverage.
          // This frame: kUseChannel0.

          if (num_output_channels == 1) {
            // Crossfade both channels from using the channel average to using
            // the content in channel 0.
            CrossFadeFromAverageInToChannel0(/*crossfade_to=*/channel0,
                                             channel0, channel1);
          } else {
            // Crossfade both channels from using the channel average to using
            // the content in channel 0.
            CrossFadeFromAverageToSingleChannelContent(
                /*crossfade_to=*/channel0, channel0, channel1);
          }
          break;
        }
      }
      break;
    }
    case StereoMixingVariant::kUseChannel1: {
      switch (previous_mixing_variant_) {
        case StereoMixingVariant::kUseBothChannels: {
          // Last frame: kUseBothChannels.
          // This frame: kUseChannel1.

          // Crossfade channel 0 from using content in channel 1 to using
          // content in channel 1.
          CrossFadeFromSingleChannelToSingleChannel(
              /*crossfade_from=*/channel0,
              /*crossfade_to=*/channel1,
              /*destination=*/channel0);
          break;
        }
        case StereoMixingVariant::kUseChannel0: {
          // Last frame: kUseChannel0.
          // This frame: kUseChannel1.

          // Crossfade channel 0 from using content in channel 0 to using
          // content in channel 1.
          CrossFadeFromSingleChannelToSingleChannel(
              /*crossfade_from=*/channel0,
              /*crossfade_to=*/channel1,
              /*destination=*/channel0);
          if (num_output_channels == 2) {
            // Crossfade channel 1 from using content in channel 0 to using
            // content in channel 1.
            CopyChannelContent(/*source=*/channel0,
                               /*destination=*/channel1);
          }
          break;
        }
        case StereoMixingVariant::kUseChannel1: {
          // Last frame: kUseChannel1.
          // This frame: kUseChannel1.

          // Copy content of channel 1 into channel 0, no cross-fading needed.
          CopyChannelContent(/*source=*/channel1,
                             /*destination=*/channel0);
          break;
        }
        case StereoMixingVariant::kUseAverage: {
          // Last frame: kUseAverage.
          // This frame: kUseChannel1.

          if (num_output_channels == 1) {
            // Crossfade channel 0 from using the channel average to using the
            // content in channel 1.
            CrossFadeFromAverageInToChannel0(/*crossfade_to=*/channel1,
                                             channel0, channel1);
          } else {
            // Crossfade both channels from using the channel average to using
            // the content in channel 1.
            CrossFadeFromAverageToSingleChannelContent(
                /*crossfade_to=*/channel1, channel0, channel1);
          }
          break;
        }
      }
      break;
    }
    case StereoMixingVariant::kUseAverage: {
      switch (previous_mixing_variant_) {
        case StereoMixingVariant::kUseBothChannels: {
          // Last frame: kUseBothChannels.
          // This frame: kUseAverage.
          if (num_output_channels == 1) {
            // Crossfade channel 0 to using the channel average.
            CrossFadeChannel0ToAverage(/*crossfade_from=*/channel0, channel0,
                                       channel1);
          } else {
            // Crossfade both channels to using the channel average.
            CrossFadeFromBothChannelsToAverage(channel0, channel1);
          }
          break;
        }
        case StereoMixingVariant::kUseChannel0: {
          // Last frame: kUseChannel0.
          // This frame: kUseAverage.
          if (num_output_channels == 1) {
            // Crossfade channel 0 to using the channel average.
            CrossFadeChannel0ToAverage(/*crossfade_from=*/channel0, channel0,
                                       channel1);
          } else {
            // Crossfade both channels to using the content from channel 0 to
            // using the channel average.
            CrossFadeFromSingleChannelContentToAverage(
                /*crossfade_from=*/channel0, channel0, channel1);
          }
          break;
        }
        case StereoMixingVariant::kUseChannel1: {
          // Last frame: kUseChannel1.
          // This frame: kUseAverage.
          if (num_output_channels == 1) {
            // Crossfade channel 0 to using the channel average.
            CrossFadeChannel0ToAverage(/*crossfade_from=*/channel1, channel0,
                                       channel1);
          } else {
            // Crossfade both channels to using the content from channel 1 to
            // using the channel average.

            CrossFadeFromSingleChannelContentToAverage(
                /*crossfade_from=*/channel1, channel0, channel1);
          }
          break;
        }
        case StereoMixingVariant::kUseAverage: {
          // Last frame: kUseAverage.
          // This frame: kUseAverage.
          if (num_output_channels == 1) {
            // Simply store the average into channel 0, no crossfade needed.
            StoreChannelAverageIntoChannel0(channel0, channel1);
          } else {
            // Simply store the average into both channels, no crossfade needed.
            StoreChannelAverageIntoBothChannels(channel0, channel1);
          }
          break;
        }
      }
      break;
    }
  }

  previous_mixing_variant_ = mixing_variant;
}

void ChannelContentRemixer::CopyChannelContent(
    ArrayView<const float> source,
    ArrayView<float> destination) const {
  std::copy(source.begin(), source.end(), destination.begin());
}

void ChannelContentRemixer::StoreChannelAverageIntoBothChannels(
    ArrayView<float> channel0,
    ArrayView<float> channel1) const {
  for (size_t k = 0; k < channel0.size(); ++k) {
    float average = (channel0[k] + channel1[k]) * 0.5f;
    channel0[k] = average;
    channel1[k] = average;
  }
}

void ChannelContentRemixer::CrossFadeFromSingleChannelToSingleChannel(
    ArrayView<const float> crossfade_from,
    ArrayView<const float> crossfade_to,
    ArrayView<float> destination) const {
  for (size_t k = 0; k < destination.size(); ++k) {
    const float scaling = k * one_by_num_samples_per_channel_;
    destination[k] =
        (1.0f - scaling) * crossfade_from[k] + scaling * crossfade_to[k];
  }
}

void ChannelContentRemixer::CrossFadeFromSingleChannelContentToAverage(
    ArrayView<const float> crossfade_from,
    ArrayView<float> channel0,
    ArrayView<float> channel1) const {
  for (size_t k = 0; k < channel0.size(); ++k) {
    const float scaling = k * one_by_num_samples_per_channel_;

    float average = (channel0[k] + channel1[k]) * 0.5f;
    float sample = (1.0f - scaling) * crossfade_from[k] + scaling * average;

    channel0[k] = sample;
    channel1[k] = sample;
  }
}

void ChannelContentRemixer::CrossFadeFromAverageToSingleChannelContent(
    ArrayView<const float> crossfade_to,
    ArrayView<float> channel0,
    ArrayView<float> channel1) const {
  for (size_t k = 0; k < channel0.size(); ++k) {
    const float scaling = k * one_by_num_samples_per_channel_;

    float average = (channel0[k] + channel1[k]) * 0.5f;
    float sample = (1.0f - scaling) * average + scaling * crossfade_to[k];
    channel0[k] = sample;
    channel1[k] = sample;
  }
}

void ChannelContentRemixer::CrossFadeFromAverageToBothChannels(
    ArrayView<float> channel0,
    ArrayView<float> channel1) const {
  for (size_t k = 0; k < channel0.size(); ++k) {
    const float scaling = k * one_by_num_samples_per_channel_;

    float scaled_average =
        (1.0f - scaling) * (channel0[k] + channel1[k]) * 0.5f;
    channel0[k] = scaled_average + scaling * channel0[k];
    channel1[k] = scaled_average + scaling * channel1[k];
  }
}

void ChannelContentRemixer::CrossFadeFromBothChannelsToAverage(
    ArrayView<float> channel0,
    ArrayView<float> channel1) const {
  for (size_t k = 0; k < channel0.size(); ++k) {
    const float scaling = k * one_by_num_samples_per_channel_;

    float scaled_average = scaling * (channel0[k] + channel1[k]) * 0.5f;
    channel0[k] = (1.0f - scaling) * channel0[k] + scaled_average;
    channel1[k] = (1.0f - scaling) * channel1[k] + scaled_average;
  }
}

void ChannelContentRemixer::CrossFadeFromAverageInToChannel0(
    ArrayView<const float> crossfade_to,
    ArrayView<float> channel0,
    ArrayView<float> channel1) const {
  for (size_t k = 0; k < channel0.size(); ++k) {
    const float scaling = k * one_by_num_samples_per_channel_;

    float average = (channel0[k] + channel1[k]) * 0.5f;
    channel0[k] = (1.0f - scaling) * average + scaling * crossfade_to[k];
  }
}

void ChannelContentRemixer::CrossFadeChannel0ToAverage(
    ArrayView<const float> crossfade_from,
    ArrayView<float> channel0,
    ArrayView<const float> channel1) const {
  for (size_t k = 0; k < channel0.size(); ++k) {
    const float scaling = k * one_by_num_samples_per_channel_;

    float average = (channel0[k] + channel1[k]) * 0.5f;
    channel0[k] = (1.0f - scaling) * crossfade_from[k] + scaling * average;
  }
}

void ChannelContentRemixer::StoreChannelAverageIntoChannel0(
    ArrayView<float> channel0,
    ArrayView<const float> channel1) const {
  for (size_t k = 0; k < channel0.size(); ++k) {
    float average = (channel0[k] + channel1[k]) * 0.5f;
    channel0[k] = average;
  }
}

}  // namespace webrtc
