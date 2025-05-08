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

#include <stddef.h>

#include <functional>
#include <map>
#include <unordered_set>
#include <vector>

#include "absl/strings/string_view.h"
#include "api/audio_codecs/audio_format.h"
#include "api/field_trials_view.h"
#include "api/media_types.h"
#include "api/video_codecs/sdp_video_format.h"
#include "media/base/codec.h"
#include "media/base/codec_list.h"
#include "media/base/media_constants.h"
#include "media/base/media_engine.h"
#include "rtc_base/logging.h"

namespace webrtc {

namespace {

// Create the voice codecs. Do not allocate payload types at this time.
std::vector<Codec> CollectAudioCodecs(
    const std::vector<AudioCodecSpec>& specs) {
  std::vector<Codec> out;

  // Only generate CN payload types for these clockrates:
  std::map<int, bool, std::greater<int>> generate_cn = {{8000, false}};
  // Only generate telephone-event payload types for these clockrates:
  std::map<int, bool, std::greater<int>> generate_dtmf = {{8000, false},
                                                          {48000, false}};

  for (const auto& spec : specs) {
    Codec codec = CreateAudioCodec(spec.format);
    if (spec.info.supports_network_adaption) {
      codec.AddFeedbackParam(
          FeedbackParam(kRtcpFbParamTransportCc, kParamValueEmpty));
    }

    if (spec.info.allow_comfort_noise) {
      // Generate a CN entry if the decoder allows it and we support the
      // clockrate.
      auto cn = generate_cn.find(spec.format.clockrate_hz);
      if (cn != generate_cn.end()) {
        cn->second = true;
      }
    }

    // Generate a telephone-event entry if we support the clockrate.
    auto dtmf = generate_dtmf.find(spec.format.clockrate_hz);
    if (dtmf != generate_dtmf.end()) {
      dtmf->second = true;
    }

    out.push_back(codec);

    // TODO(hta):  Don't assign RED codecs until we know that the PT for Opus
    // is final
    if (codec.name == kOpusCodecName) {
      // We don't know the PT to put into the RED fmtp parameter yet.
      // Leave it out.
      Codec red_codec = CreateAudioCodec({kRedCodecName, 48000, 2});
      out.push_back(red_codec);
    }
  }

  // Add CN codecs after "proper" audio codecs.
  for (const auto& cn : generate_cn) {
    if (cn.second) {
      Codec cn_codec = CreateAudioCodec({kCnCodecName, cn.first, 1});
      out.push_back(cn_codec);
    }
  }

  // Add telephone-event codecs last.
  for (const auto& dtmf : generate_dtmf) {
    if (dtmf.second) {
      Codec dtmf_codec = CreateAudioCodec({kDtmfCodecName, dtmf.first, 1});
      out.push_back(dtmf_codec);
    }
  }
  return out;
}

// Get the default set of supported codecs.
// is_decoder_factory is needed to keep track of the implict assumption that any
// H264 decoder also supports constrained base line profile.
// Also, is_decoder_factory is used to decide whether FlexFEC video format
// should be advertised as supported.
template <class T>
std::vector<webrtc::SdpVideoFormat> GetDefaultSupportedFormats(
    const T* factory,
    bool is_decoder_factory,
    const webrtc::FieldTrialsView& trials) {
  if (!factory) {
    return {};
  }

  std::vector<webrtc::SdpVideoFormat> supported_formats =
      factory->GetSupportedFormats();
  if (is_decoder_factory) {
    AddH264ConstrainedBaselineProfileToSupportedFormats(&supported_formats);
  }

  if (supported_formats.empty())
    return supported_formats;

  supported_formats.push_back(webrtc::SdpVideoFormat(kRedCodecName));
  supported_formats.push_back(webrtc::SdpVideoFormat(kUlpfecCodecName));
  // flexfec-03 is always supported as receive codec and as send codec
  // only if WebRTC-FlexFEC-03-Advertised is enabled
  if (is_decoder_factory || trials.IsEnabled("WebRTC-FlexFEC-03-Advertised")) {
    webrtc::SdpVideoFormat flexfec_format(kFlexfecCodecName);
    // This value is currently arbitrarily set to 10 seconds. (The unit
    // is microseconds.) This parameter MUST be present in the SDP, but
    // we never use the actual value anywhere in our code however.
    // TODO(brandtr): Consider honouring this value in the sender and receiver.
    flexfec_format.parameters = {{kFlexfecFmtpRepairWindow, "10000000"}};
    supported_formats.push_back(flexfec_format);
  }
  return supported_formats;
}

std::vector<Codec> CollectVideoCodecs(
    const std::vector<webrtc::SdpVideoFormat>& supported_formats,
    bool include_rtx) {
  RTC_LOG(LS_ERROR) << "DEBUG: Collect video codecs, rtx = " << include_rtx;
  std::unordered_set<int> used_payload_types;
  std::vector<Codec> output_codecs;
  for (const auto& supported_format : supported_formats) {
    Codec codec = CreateVideoCodec(supported_format);
    if (include_rtx) {
      Codec::ResiliencyType resiliency_type = codec.GetResiliencyType();
      // FEC codecs do not use retransmission.
      if (resiliency_type == Codec::ResiliencyType::kFlexfec ||
          resiliency_type == Codec::ResiliencyType::kUlpfec) {
        // Do not mark
      } else {
        // Mark the codec as needing its RTX when PT is allocated
        codec.rtx_pt = Codec::kIdNotSet;
      }
    }
    output_codecs.push_back(codec);
  }
  return output_codecs;
}

}  // namespace

TypedCodecVendor::TypedCodecVendor(MediaEngineInterface* media_engine,
                                   MediaType type,
                                   bool is_sender,
                                   bool rtx_enabled,
                                   const FieldTrialsView& trials) {
  if (trials.IsEnabled("WebRTC-PayloadTypesInTransport")) {
    RTC_LOG(LS_ERROR) << "DEBUG: New video codec collection";
    // Get the capabilities from the factory and compute the codecs.
    if (type == MediaType::AUDIO) {
      if (is_sender) {
        if (media_engine->voice().encoder_factory()) {
          codecs_ = CodecList::CreateFromTrustedData(CollectAudioCodecs(
              media_engine->voice().encoder_factory()->GetSupportedEncoders()));
        } else {
          RTC_LOG(LS_WARNING)
              << "No voice encoder factory. Should only happen in test.";
        }
      } else {
        if (media_engine->voice().decoder_factory()) {
          codecs_ = CodecList::CreateFromTrustedData(CollectAudioCodecs(
              media_engine->voice().decoder_factory()->GetSupportedDecoders()));
        } else {
          RTC_LOG(LS_WARNING)
              << "No voice decoder factory. Should only happen in test.";
        }
      }
    } else {
      if (is_sender) {
        if (media_engine->video().encoder_factory()) {
          codecs_ = CodecList::CreateFromTrustedData(
              CollectVideoCodecs(GetDefaultSupportedFormats(
                                     media_engine->video().encoder_factory(),
                                     /* is_decoder_factory= */ false, trials),
                                 rtx_enabled));
        } else {
          RTC_LOG(LS_WARNING)
              << "No video encoder factory. Should only happen in tests.";
        }
      } else {
        if (media_engine->video().decoder_factory()) {
          codecs_ = CodecList::CreateFromTrustedData(
              CollectVideoCodecs(GetDefaultSupportedFormats(
                                     media_engine->video().encoder_factory(),
                                     /* is_decoder_factory= */ true, trials),
                                 rtx_enabled));
          RTC_LOG(LS_ERROR) << "DEBUG: decoder codecs populated";
          for (const auto& codec : codecs_) {
            RTC_LOG(LS_ERROR) << "DEBUG: decoder " << codec;
          }
        } else {
          RTC_LOG(LS_WARNING)
              << "No video decoder factory. Should only happen in tests.";
        }
      }
    }
  } else {
    RTC_LOG(LS_ERROR) << "DEBUG: Old video codec collection";
    // Use current mechanisms for getting codecs from media engine.
    if (type == MediaType::AUDIO) {
      if (is_sender) {
        codecs_ = CodecList::CreateFromTrustedData(
            media_engine->voice().LegacySendCodecs());
      } else {
        codecs_ = CodecList::CreateFromTrustedData(
            media_engine->voice().LegacyRecvCodecs());
      }
    } else {
      if (is_sender) {
        codecs_ = CodecList::CreateFromTrustedData(
            media_engine->video().LegacySendCodecs(rtx_enabled));
      } else {
        codecs_ = CodecList::CreateFromTrustedData(
            media_engine->video().LegacyRecvCodecs(rtx_enabled));
      }
    }
  }
}

}  // namespace webrtc
