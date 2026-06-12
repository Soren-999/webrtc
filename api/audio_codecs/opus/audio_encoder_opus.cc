/*
 *  Copyright (c) 2017 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/audio_codecs/opus/audio_encoder_opus.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "absl/strings/match.h"
#include "api/audio_codecs/audio_encoder.h"
#include "api/audio_codecs/audio_encoder_factory.h"
#include "api/audio_codecs/audio_format.h"
#include "api/audio_codecs/opus/audio_encoder_opus_config.h"
#include "api/environment/environment.h"
#include "modules/audio_coding/codecs/opus/audio_encoder_multi_channel_opus_impl.h"
#include "modules/audio_coding/codecs/opus/audio_encoder_opus.h"
#include "rtc_base/checks.h"

namespace webrtc {
namespace {

// Maps the canonical surround Opus formats "opus/48000/6" (5.1) and
// "opus/48000/8" (7.1) onto the standard Opus channel mapping family 1 layout
// (RFC 7845 5.1.1) by injecting the default num_streams / coupled_streams /
// channel_mapping fmtp parameters and renaming to "multiopus", so the existing
// multi-stream parser can handle them. Any of these parameters already present
// on the incoming format is preserved. Returns nullopt for formats that are
// not surround "opus".
std::optional<SdpAudioFormat> AsMultiStreamOpus(const SdpAudioFormat& format) {
  if (!absl::EqualsIgnoreCase(format.name, "opus")) {
    return std::nullopt;
  }
  auto params = format.parameters;
  if (format.num_channels == 6) {
    params.emplace("num_streams", "4");
    params.emplace("coupled_streams", "2");
    params.emplace("channel_mapping", "0,4,1,2,3,5");
  } else if (format.num_channels == 8) {
    params.emplace("num_streams", "5");
    params.emplace("coupled_streams", "3");
    params.emplace("channel_mapping", "0,6,1,2,3,4,5,7");
  } else {
    return std::nullopt;
  }
  return SdpAudioFormat("multiopus", format.clockrate_hz, format.num_channels,
                        std::move(params));
}

}  // namespace

std::optional<AudioEncoderOpusConfig> AudioEncoderOpus::SdpToConfig(
    const SdpAudioFormat& format) {
  if (absl::EqualsIgnoreCase(format.name, "multiopus")) {
    return AudioEncoderMultiChannelOpusImpl::SdpToConfig(format);
  }
  // Surround "opus/48000/6" (5.1) and "opus/48000/8" (7.1) encode through the
  // same multi-stream path as "multiopus", using the standard channel layout.
  if (std::optional<SdpAudioFormat> multi_stream = AsMultiStreamOpus(format)) {
    return AudioEncoderMultiChannelOpusImpl::SdpToConfig(*multi_stream);
  }
  return AudioEncoderOpusImpl::SdpToConfig(format);
}

void AudioEncoderOpus::AppendSupportedEncoders(
    std::vector<AudioCodecSpec>* specs) {
  AudioEncoderOpusImpl::AppendSupportedEncoders(specs);

  // Surround Opus, advertised under the canonical "opus/48000/6" (5.1) and
  // "opus/48000/8" (7.1) formats. The channel count alone selects the standard
  // channel mapping family 1 layout, so no explicit stream parameters are
  // emitted; SdpToConfig fills them in on the way back.
  for (const size_t num_channels : {6, 8}) {
    SdpAudioFormat format("opus", 48000, num_channels,
                          {{"minptime", "10"}, {"useinbandfec", "1"}});
    std::optional<AudioEncoderOpusConfig> config = SdpToConfig(format);
    RTC_DCHECK(config.has_value());
    specs->push_back({std::move(format), QueryAudioEncoder(*config)});
  }
}

AudioCodecInfo AudioEncoderOpus::QueryAudioEncoder(
    const AudioEncoderOpusConfig& config) {
  if (!config.channel_mapping.empty()) {
    return AudioEncoderMultiChannelOpusImpl::QueryAudioEncoder(config);
  }
  return AudioEncoderOpusImpl::QueryAudioEncoder(config);
}

std::unique_ptr<AudioEncoder> AudioEncoderOpus::MakeAudioEncoder(
    const Environment& env,
    AudioEncoderOpusConfig config,
    const AudioEncoderFactory::Options& options) {
  if (!config.IsOk()) {
    RTC_DCHECK_NOTREACHED();
    return nullptr;
  }
  if (!config.channel_mapping.empty()) {
    return AudioEncoderMultiChannelOpusImpl::MakeAudioEncoder(
        std::move(config), options.payload_type);
  }
  return std::make_unique<AudioEncoderOpusImpl>(env, std::move(config),
                                                options.payload_type);
}

}  // namespace webrtc
