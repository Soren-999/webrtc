/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef MODULES_AUDIO_PROCESSING_STEREO_REMIXER_STEREO_REMIXER_H_
#define MODULES_AUDIO_PROCESSING_STEREO_REMIXER_STEREO_REMIXER_H_

#include <stddef.h>

#include <optional>
#include <vector>

#include "api/array_view.h"
#include "modules/audio_processing/stereo_remixer/audio_content_analyzer.h"
#include "modules/audio_processing/stereo_remixer/channel_content_remixer.h"

namespace webrtc {

class StereoRemixer {
 public:
  explicit StereoRemixer(size_t num_samples_per_channel);
  StereoRemixer(const StereoRemixer&) = delete;
  StereoRemixer& operator=(const StereoRemixer&) = delete;

  void Remix(size_t num_output_channels,
             ArrayView<float> channel0,
             ArrayView<float> channel1);

 private:
  AudioContentAnalyzer audio_content_analyzer_;
  ChannelContentRemixer channel_content_mixer_;
  StereoMixingVariant mixing_variant_;
};

}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_STEREO_REMIXER_STEREO_REMIXER_H_
