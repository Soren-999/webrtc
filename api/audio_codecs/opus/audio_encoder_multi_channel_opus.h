/*
 *  Copyright (c) 2019 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_AUDIO_CODECS_OPUS_AUDIO_ENCODER_MULTI_CHANNEL_OPUS_H_
#define API_AUDIO_CODECS_OPUS_AUDIO_ENCODER_MULTI_CHANNEL_OPUS_H_

#include <memory>
#include <optional>
#include <vector>

#include "api/audio_codecs/audio_codec_pair_id.h"
#include "api/audio_codecs/audio_encoder.h"
#include "api/audio_codecs/audio_format.h"
#include "api/audio_codecs/opus/audio_encoder_opus.h"
#include "api/audio_codecs/opus/audio_encoder_opus_config.h"
#include "api/field_trials_view.h"
#include "rtc_base/system/rtc_export.h"

namespace webrtc {

// Backward-compat name for AudioEncoderOpus restricted to multi-stream
// (multiopus) formats. Encoding logic lives in AudioEncoderOpus; this
// wrapper exists so existing factory registrations and call sites that
// reference AudioEncoderMultiChannelOpus continue to compile.
struct RTC_EXPORT AudioEncoderMultiChannelOpus {
  using Config = AudioEncoderOpusConfig;

  static std::optional<Config> SdpToConfig(const SdpAudioFormat& format) {
    return AudioEncoderOpus::SdpToConfig(format);
  }

  // Advertises only multiopus surround formats (5.1, 7.1).
  static void AppendSupportedEncoders(std::vector<AudioCodecSpec>* specs);

  static AudioCodecInfo QueryAudioEncoder(const Config& config) {
    return AudioEncoderOpus::QueryAudioEncoder(config);
  }

  // Legacy overload kept for callers that don't have an Environment.
  // Surround configs only.
  static std::unique_ptr<AudioEncoder> MakeAudioEncoder(
      Config config,
      int payload_type,
      std::optional<AudioCodecPairId> codec_pair_id = std::nullopt,
      const FieldTrialsView* field_trials = nullptr);
};

}  // namespace webrtc

#endif  // API_AUDIO_CODECS_OPUS_AUDIO_ENCODER_MULTI_CHANNEL_OPUS_H_
