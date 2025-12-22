/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_AUDIO_CODECS_OPUS_AUDIO_DECODER_OPUS_CONFIG_H_
#define API_AUDIO_CODECS_OPUS_AUDIO_DECODER_OPUS_CONFIG_H_

#include <cstdint>
#include <optional>

#include "api/array_view.h"
#include "api/ref_count.h"
#include "api/scoped_refptr.h"
#include "rtc_base/system/rtc_export.h"

namespace webrtc {

class RTC_EXPORT AudioDecoderOpusLatencyCallback : public RefCountInterface {
 public:
  virtual ~AudioDecoderOpusLatencyCallback() = default;
  virtual void OnData(ArrayView<const uint8_t> payload) = 0;
};

struct AudioDecoderOpusConfig {
  bool IsOk() const {
    if (sample_rate_hz != 16000 && sample_rate_hz != 48000) {
      return false;
    }
    return !num_channels.has_value() || *num_channels == 1 ||
           *num_channels == 2;
  }
  int sample_rate_hz = 48000;
  std::optional<int> num_channels;
  bool e2e_latency_enabled = false;
  scoped_refptr<AudioDecoderOpusLatencyCallback> on_latency_metadata;
};

}  // namespace webrtc

#endif  // API_AUDIO_CODECS_OPUS_AUDIO_DECODER_OPUS_CONFIG_H_
