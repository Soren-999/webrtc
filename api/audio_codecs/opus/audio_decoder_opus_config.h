/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_AUDIO_CODECS_OPUS_AUDIO_DECODER_OPUS_CONFIG_H_
#define API_AUDIO_CODECS_OPUS_AUDIO_DECODER_OPUS_CONFIG_H_

#include <cstddef>
#include <optional>
#include <vector>

#include "api/audio_codecs/audio_decoder.h"
#include "rtc_base/system/rtc_export.h"

namespace webrtc {

// Unified config covering both single-stream Opus (mono/stereo) and
// multi-stream Opus (a.k.a. multiopus, e.g. 5.1/7.1 surround).
// `channel_mapping` empty => single-stream; non-empty => multi-stream.
struct RTC_EXPORT AudioDecoderOpusConfig {
  bool IsOk() const {
    if (sample_rate_hz != 16'000 && sample_rate_hz != 48'000) {
      return false;
    }
    if (channel_mapping.empty()) {
      // Single-stream branch.
      return !num_channels.has_value() || *num_channels == 1 ||
             *num_channels == 2;
    }
    // Multi-stream branch.
    if (!num_channels.has_value() || *num_channels < 1 ||
        *num_channels > AudioDecoder::kMaxNumberOfChannels || num_streams < 0 ||
        coupled_streams < 0) {
      return false;
    }
    if (num_streams < coupled_streams) {
      return false;
    }
    if (channel_mapping.size() != static_cast<size_t>(*num_channels)) {
      return false;
    }
    // Every mono stream codes one channel, every coupled stream codes two.
    const int max_coded_channel = num_streams + coupled_streams;
    for (const auto& x : channel_mapping) {
      // Coded channels >= max_coded_channel don't exist. Except for 255, which
      // tells Opus to put silence in output channel x.
      if (x >= max_coded_channel && x != 255) {
        return false;
      }
    }
    if (max_coded_channel >= 255) {
      return false;
    }
    return true;
  }

  int sample_rate_hz = 48'000;
  std::optional<int> num_channels;

  // Multi-stream only (ignored when channel_mapping is empty).
  // Number of mono or stereo encoded Opus streams (RFC 7845 5.1.1).
  int num_streams = 0;
  // Number of channel pairs coupled together; must be <= num_streams.
  int coupled_streams = 0;
  // Channel mapping table from encoded streams to output channels.
  std::vector<unsigned char> channel_mapping;
};

}  // namespace webrtc

#endif  // API_AUDIO_CODECS_OPUS_AUDIO_DECODER_OPUS_CONFIG_H_
