/*
 *  Copyright (c) 2019 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/audio_codecs/opus_audio_decoder_factory.h"

#include "api/audio_codecs/audio_decoder_factory.h"
#include "api/audio_codecs/audio_decoder_factory_template.h"
#include "api/audio_codecs/opus/audio_decoder_opus.h"
#include "api/scoped_refptr.h"

namespace webrtc {

scoped_refptr<AudioDecoderFactory> CreateOpusAudioDecoderFactory() {
  // AudioDecoderOpus's SdpToConfig accepts both "opus" (mono/stereo) and
  // "multiopus" (5.1/7.1) formats. AppendSupportedDecoders advertises only
  // the mono/stereo form, preserving the previous "multiopus is decodable
  // but not advertised" behavior.
  return CreateAudioDecoderFactory<AudioDecoderOpus>();
}

}  // namespace webrtc
