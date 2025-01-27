/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

// Codec list handling.
// This is removed from MediaSessionDescriptionFactory, because that's not
// where it should live. The Transceiver should vend this information.

// TODO: bugs.webrtc.org/360058654 - complete the architectural changes
// The list of things to be done:
// - Make as much as possible private
// - Split object usage into a video object and an audio object
// - Remove audio/video from the call names, merge code where possible
// - Make the class instances owned by transceivers
// For cleanliness:
// - Thread guard

#ifndef PC_CODEC_VENDOR_H_
#define PC_CODEC_VENDOR_H_

#include <vector>

#include "api/rtc_error.h"
#include "api/rtp_transceiver_direction.h"
#include "media/base/codec.h"
#include "media/base/codec_list.h"
#include "media/base/media_engine.h"
#include "pc/media_options.h"
#include "pc/session_description.h"

namespace cricket {

class CodecVendor {
 public:
  CodecVendor(MediaEngineInterface* media_engine, bool rtx_enabled);

  const CodecList& GetAudioCodecsForOffer(
      const webrtc::RtpTransceiverDirection& direction) const;
  const CodecList& GetAudioCodecsForAnswer(
      const webrtc::RtpTransceiverDirection& offer,
      const webrtc::RtpTransceiverDirection& answer) const;
  const CodecList& GetVideoCodecsForOffer(
      const webrtc::RtpTransceiverDirection& direction) const;
  const CodecList& GetVideoCodecsForAnswer(
      const webrtc::RtpTransceiverDirection& offer,
      const webrtc::RtpTransceiverDirection& answer) const;
  void GetCodecsForOffer(
      const std::vector<const ContentInfo*>& current_active_contents,
      Codecs* audio_codecs,
      Codecs* video_codecs) const;
  void GetCodecsForAnswer(
      const std::vector<const ContentInfo*>& current_active_contents,
      const SessionDescription& remote_offer,
      Codecs* audio_codecs,
      Codecs* video_codecs) const;

  // Static functions that logically belong here.
  // Refactoring will probably make them member functions.
  static webrtc::RTCErrorOr<std::vector<Codec>> GetNegotiatedCodecsForOffer(
      const MediaDescriptionOptions& media_description_options,
      const MediaSessionOptions& session_options,
      const ContentInfo* current_content,
      const CodecList& codecs,
      const CodecList& supported_codecs);

  static webrtc::RTCErrorOr<Codecs> GetNegotiatedCodecsForAnswer(
      const MediaDescriptionOptions& media_description_options,
      const MediaSessionOptions& session_options,
      const ContentInfo* current_content,
      const CodecList& codecs,
      const CodecList& supported_codecs);

  static void NegotiateCodecs(const CodecList& local_codecs,
                              const CodecList& offered_codecs,
                              std::vector<Codec>* negotiated_codecs,
                              bool keep_offer_order);

 private:
  const CodecList& audio_sendrecv_codecs() const;
  const CodecList& audio_send_codecs() const;
  const CodecList& audio_recv_codecs() const;
  void set_audio_codecs(const CodecList& send_codecs,
                        const CodecList& recv_codecs);
  void set_audio_codecs(const std::vector<Codec>& send_codecs,
                        const std::vector<Codec>& recv_codecs) {
    set_audio_codecs(CodecList(send_codecs), CodecList(recv_codecs));
  }
  const CodecList& video_sendrecv_codecs() const;
  const CodecList& video_send_codecs() const;
  const CodecList& video_recv_codecs() const;
  void set_video_codecs(const CodecList& send_codecs,
                        const CodecList& recv_codecs);
  void set_video_codecs(const std::vector<Codec>& send_codecs,
                        const std::vector<Codec>& recv_codecs) {
    set_video_codecs(CodecList(send_codecs), CodecList(recv_codecs));
  }

  void ComputeAudioCodecsIntersectionAndUnion();

  void ComputeVideoCodecsIntersectionAndUnion();

 private:
  CodecList audio_send_codecs_;
  CodecList audio_recv_codecs_;
  // Intersection of send and recv.
  CodecList audio_sendrecv_codecs_;
  // Union of send and recv.
  CodecList all_audio_codecs_;
  CodecList video_send_codecs_;
  CodecList video_recv_codecs_;
  // Intersection of send and recv.
  CodecList video_sendrecv_codecs_;
  // Union of send and recv.
  CodecList all_video_codecs_;
};

}  // namespace cricket

#endif  // PC_CODEC_VENDOR_H_
