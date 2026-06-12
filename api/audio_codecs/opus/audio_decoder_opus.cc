/*
 *  Copyright (c) 2017 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/audio_codecs/opus/audio_decoder_opus.h"

#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "absl/strings/match.h"
#include "api/audio_codecs/audio_decoder.h"
#include "api/audio_codecs/audio_format.h"
#include "api/environment/environment.h"
#include "api/field_trials_view.h"
#include "modules/audio_coding/codecs/opus/audio_decoder_multi_channel_opus_impl.h"
#include "modules/audio_coding/codecs/opus/audio_decoder_opus.h"
#include "rtc_base/checks.h"

namespace webrtc {
namespace {

int GetDefaultNumChannels(const FieldTrialsView& field_trials) {
  return field_trials.IsEnabled("WebRTC-Audio-OpusDecodeStereoByDefault") ? 2
                                                                          : 1;
}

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

std::optional<AudioDecoderOpus::Config> AudioDecoderOpus::SdpToConfig(
    const SdpAudioFormat& format) {
  if (format.clockrate_hz != 48000) {
    return std::nullopt;
  }

  // Multi-stream (multiopus) branch.
  if (absl::EqualsIgnoreCase(format.name, "multiopus")) {
    return AudioDecoderMultiChannelOpusImpl::SdpToConfig(format);
  }

  // Surround "opus/48000/6" (5.1) and "opus/48000/8" (7.1) decode through the
  // same multi-stream path as "multiopus", using the standard channel layout.
  if (std::optional<SdpAudioFormat> multi_stream = AsMultiStreamOpus(format)) {
    return AudioDecoderMultiChannelOpusImpl::SdpToConfig(*multi_stream);
  }

  // Single-stream (opus) branch.
  if (!absl::EqualsIgnoreCase(format.name, "opus") ||
      format.num_channels != 2) {
    return std::nullopt;
  }

  Config config;

  // Parse the "stereo" codec parameter. If set, it overrides the default
  // number of channels.
  const auto stereo_param = format.parameters.find("stereo");
  if (stereo_param != format.parameters.end()) {
    if (stereo_param->second == "0") {
      config.num_channels = 1;
    } else if (stereo_param->second == "1") {
      config.num_channels = 2;
    } else {
      // Malformed stereo parameter.
      return std::nullopt;
    }
  }

  if (!config.IsOk()) {
    RTC_DCHECK_NOTREACHED();
    return std::nullopt;
  }
  return config;
}

void AudioDecoderOpus::AppendSupportedDecoders(
    std::vector<AudioCodecSpec>* specs) {
  AudioCodecInfo opus_info{48000, 1, 64000, 6000, 510000};
  opus_info.allow_comfort_noise = false;
  opus_info.supports_network_adaption = true;
  SdpAudioFormat opus_format(
      {"opus", 48000, 2, {{"minptime", "10"}, {"useinbandfec", "1"}}});
  specs->push_back({.format = std::move(opus_format), .info = opus_info});

  // Surround Opus, advertised under the canonical "opus/48000/6" (5.1) and
  // "opus/48000/8" (7.1) formats. The channel count alone selects the standard
  // channel mapping family 1 layout, so no explicit stream parameters are
  // emitted; SdpToConfig fills them in on the way back.
  {
    AudioCodecInfo surround_5_1_info{48000, 6, /*default_bitrate_bps=*/128000};
    surround_5_1_info.allow_comfort_noise = false;
    surround_5_1_info.supports_network_adaption = false;
    specs->push_back(
        {.format = SdpAudioFormat("opus", 48000, 6,
                                  {{"minptime", "10"}, {"useinbandfec", "1"}}),
         .info = surround_5_1_info});
  }
  {
    AudioCodecInfo surround_7_1_info{48000, 8, /*default_bitrate_bps=*/200000};
    surround_7_1_info.allow_comfort_noise = false;
    surround_7_1_info.supports_network_adaption = false;
    specs->push_back(
        {.format = SdpAudioFormat("opus", 48000, 8,
                                  {{"minptime", "10"}, {"useinbandfec", "1"}}),
         .info = surround_7_1_info});
  }
}

std::unique_ptr<AudioDecoder> AudioDecoderOpus::MakeAudioDecoder(
    const Environment& env,
    Config config) {
  if (!config.IsOk()) {
    RTC_DCHECK_NOTREACHED();
    return nullptr;
  }
  if (!config.channel_mapping.empty()) {
    return AudioDecoderMultiChannelOpusImpl::MakeAudioDecoder(
        std::move(config));
  }
  return std::make_unique<AudioDecoderOpusImpl>(
      env.field_trials(),
      config.num_channels.value_or(GetDefaultNumChannels(env.field_trials())),
      config.sample_rate_hz);
}

}  // namespace webrtc
