/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "pc/typed_codec_vendor.h"

#include <functional>
#include <map>
#include <string>
#include <vector>

#include "absl/base/nullability.h"
#include "absl/strings/match.h"
#include "absl/strings/string_view.h"
#include "api/audio_codecs/audio_format.h"
#include "api/field_trials_view.h"
#include "api/media_types.h"
#include "api/payload_type.h"
#include "api/video_codecs/sdp_video_format.h"
#include "media/base/codec.h"
#include "media/base/codec_list.h"
#include "media/base/media_constants.h"
#include "media/base/media_engine.h"
#include "pc/codec_configuration.h"
#include "rtc_base/checks.h"
#include "rtc_base/containers/flat_set.h"

namespace webrtc {

namespace {

std::vector<CodecConfiguration> AudioCodecConfigurationsFromFactory(
    const VoiceEngineInterface& voice,
    bool is_sender) {
  std::vector<Codec> codecs =
      is_sender ? voice.LegacySendCodecs(false) : voice.LegacyRecvCodecs(false);
  std::vector<CodecConfiguration> out;
  for (const auto& codec : codecs) {
    if (codec.IsResiliencyCodec()) {
      continue;
    }
    CodecConfiguration config;
    config.codec = codec;
    config.codec.id = PayloadType::NotSet();
    config.codec.params = codec.params;
    if (codec.name == kOpusCodecName) {
      config.resiliency.red = true;
    }
    out.push_back(config);
  }
  return out;
}

std::vector<CodecConfiguration> VideoCodecConfigurationsFromFactory(
    const VideoEngineInterface& video,
    bool is_sender,
    bool rtx_enabled,
    const FieldTrialsView& trials) {
  std::vector<Codec> codecs =
      is_sender ? video.LegacySendCodecs(false) : video.LegacyRecvCodecs(false);
  std::vector<Codec> codecs_with_rtx =
      is_sender ? video.LegacySendCodecs(true) : video.LegacyRecvCodecs(true);

  std::vector<CodecConfiguration> out;
  for (const auto& codec : codecs) {
    if (codec.IsResiliencyCodec()) {
      continue;
    }

    CodecConfiguration config;
    config.codec = codec;
    config.codec.id = PayloadType::NotSet();
    AddDefaultFeedbackParams(&config.codec, trials);
    if (rtx_enabled) {
      for (const auto& other : codecs_with_rtx) {
        if (other.name == kRtxCodecName) {
          int apt;
          if (other.GetParam(kCodecParamAssociatedPayloadType, &apt) &&
              apt == codec.id.value()) {
            config.resiliency.rtx = true;
            break;
          }
        }
      }
    }
    for (const auto& other : codecs_with_rtx) {
      if (other.name == kRedCodecName) {
        config.resiliency.red = true;
      }
      if (other.name == kUlpfecCodecName) {
        config.resiliency.ulpfec = true;
      }
      if (other.name == kFlexfecCodecName &&
          trials.IsEnabled("WebRTC-FlexFEC-03-Advertised")) {
        config.resiliency.flexfec = true;
      }
    }
    out.push_back(config);
  }
  return out;
}

Codecs CodecsFromConfigurations(
    const std::vector<CodecConfiguration>& configurations,
    MediaType type,
    bool rtx_enabled) {
  Codecs out;
  flat_set<std::string> shared_added;
  for (const auto& config : configurations) {
    out.push_back(config.codec);
    if (type == MediaType::AUDIO) {
      if (config.resiliency.red && shared_added.insert(kRedCodecName).second) {
        out.push_back(CreateAudioCodec({kRedCodecName, 48000, 2}));
      }
    } else {
      if (config.resiliency.rtx) {
        out.push_back(CreateVideoCodec(PayloadType::NotSet(), kRtxCodecName));
      }
      if (config.resiliency.red && shared_added.insert(kRedCodecName).second) {
        out.push_back(CreateVideoCodec(kRedCodecName));
        // Video RED also gets an RTX codec.
        if (rtx_enabled) {
          out.push_back(CreateVideoCodec(PayloadType::NotSet(), kRtxCodecName));
        }
      }
      if (config.resiliency.ulpfec &&
          shared_added.insert(kUlpfecCodecName).second) {
        out.push_back(CreateVideoCodec(kUlpfecCodecName));
      }
      if (config.resiliency.flexfec &&
          shared_added.insert(kFlexfecCodecName).second) {
        out.push_back(CreateVideoCodec(kFlexfecCodecName));
      }
    }
  }
  return out;
}

Codecs GetLegacyVideoCodecs(const VideoEngineInterface& video,
                            bool is_sender,
                            bool rtx_enabled) {
  return is_sender ? video.LegacySendCodecs(rtx_enabled)
                   : video.LegacyRecvCodecs(rtx_enabled);
}

Codecs GetCodecs(const MediaEngineInterface* media_engine,
                 MediaType type,
                 bool is_sender,
                 bool rtx_enabled) {
  const VoiceEngineInterface& voice = media_engine->voice();
  const VideoEngineInterface& video = media_engine->video();
  // Use current mechanisms for getting codecs from media engine.
  return (type == MediaType::AUDIO)
             ? (is_sender ? voice.LegacySendCodecs() : voice.LegacyRecvCodecs())
             : GetLegacyVideoCodecs(video, is_sender, rtx_enabled);
}

}  // namespace

TypedCodecVendor::TypedCodecVendor(const MediaEngineInterface* absl_nonnull
                                       media_engine,
                                   MediaType type,
                                   bool is_sender,
                                   bool rtx_enabled,
                                   const FieldTrialsView& trials) {
  RTC_DCHECK(media_engine != nullptr);

  if (trials.IsEnabled("WebRTC-PayloadTypesInTransport")) {
    if (type == MediaType::AUDIO) {
      configurations_ =
          AudioCodecConfigurationsFromFactory(media_engine->voice(), is_sender);
    } else {
      configurations_ = VideoCodecConfigurationsFromFactory(
          media_engine->video(), is_sender, rtx_enabled, trials);
    }
    codecs_ = CodecList::CreateFromTrustedData(
        CodecsFromConfigurations(configurations_, type, rtx_enabled));
  } else {
    codecs_ = CodecList::CreateFromTrustedData(
        GetCodecs(media_engine, type, is_sender, rtx_enabled));
  }
}

}  // namespace webrtc
