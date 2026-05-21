/*
 *  Copyright (c) 2013 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_coding/acm2/call_statistics.h"

#include <atomic>

#include "api/audio/audio_frame.h"
#include "modules/audio_coding/include/audio_coding_module_typedefs.h"
#include "rtc_base/checks.h"

namespace webrtc {

namespace acm2 {

void CallStatistics::DecodedByNetEq(AudioFrame::SpeechType speech_type,
                                    bool muted) {
  calls_to_neteq_.fetch_add(1, std::memory_order_relaxed);
  if (muted) {
    decoded_muted_output_.fetch_add(1, std::memory_order_relaxed);
  }
  switch (speech_type) {
    case AudioFrame::kNormalSpeech: {
      decoded_normal_.fetch_add(1, std::memory_order_relaxed);
      break;
    }
    case AudioFrame::kPLC: {
      decoded_neteq_plc_.fetch_add(1, std::memory_order_relaxed);
      break;
    }
    case AudioFrame::kCodecPLC: {
      decoded_codec_plc_.fetch_add(1, std::memory_order_relaxed);
      break;
    }
    case AudioFrame::kCNG: {
      decoded_cng_.fetch_add(1, std::memory_order_relaxed);
      break;
    }
    case AudioFrame::kPLCCNG: {
      decoded_plc_cng_.fetch_add(1, std::memory_order_relaxed);
      break;
    }
    case AudioFrame::kUndefined: {
      // If the audio is decoded by NetEq, `kUndefined` is not an option.
      RTC_DCHECK_NOTREACHED();
    }
  }
}

void CallStatistics::DecodedBySilenceGenerator() {
  calls_to_silence_generator_.fetch_add(1, std::memory_order_relaxed);
}

AudioDecodingCallStats CallStatistics::GetDecodingStatistics() const {
  AudioDecodingCallStats stats;
  stats.calls_to_silence_generator =
      calls_to_silence_generator_.load(std::memory_order_relaxed);
  stats.calls_to_neteq = calls_to_neteq_.load(std::memory_order_relaxed);
  stats.decoded_normal = decoded_normal_.load(std::memory_order_relaxed);
  stats.decoded_neteq_plc = decoded_neteq_plc_.load(std::memory_order_relaxed);
  stats.decoded_codec_plc = decoded_codec_plc_.load(std::memory_order_relaxed);
  stats.decoded_cng = decoded_cng_.load(std::memory_order_relaxed);
  stats.decoded_plc_cng = decoded_plc_cng_.load(std::memory_order_relaxed);
  stats.decoded_muted_output =
      decoded_muted_output_.load(std::memory_order_relaxed);
  return stats;
}

}  // namespace acm2

}  // namespace webrtc
