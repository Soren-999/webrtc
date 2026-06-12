/*
 *  Copyright (c) 2019 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/audio_codecs/opus_audio_encoder_factory.h"

#include "api/audio_codecs/audio_encoder_factory.h"
#include "api/audio_codecs/audio_encoder_factory_template.h"
#include "api/audio_codecs/opus/audio_encoder_opus.h"
#include "api/scoped_refptr.h"

namespace webrtc {

scoped_refptr<AudioEncoderFactory> CreateOpusAudioEncoderFactory() {
  // AudioEncoderOpus's SdpToConfig accepts both "opus" (mono/stereo) and
  // "multiopus" (5.1/7.1) formats. AppendSupportedEncoders advertises only
  // the mono/stereo form, preserving the previous "multiopus is encodable
  // but not advertised" behavior.
  return CreateAudioEncoderFactory<AudioEncoderOpus>();
}

}  // namespace webrtc
