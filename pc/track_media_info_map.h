/*
 *  Copyright 2016 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef PC_TRACK_MEDIA_INFO_MAP_H_
#define PC_TRACK_MEDIA_INFO_MAP_H_

#include <cstdint>
#include <map>
#include <optional>

#include "api/array_view.h"
#include "api/media_stream_interface.h"
#include "api/media_types.h"
#include "api/rtp_parameters.h"
#include "api/scoped_refptr.h"
#include "media/base/media_channel.h"
#include "rtc_base/checks.h"

namespace webrtc {
class RtpSenderInternal;
class RtpReceiverInternal;

// Audio/video tracks and sender/receiver statistical information are associated
// with each other based on attachments to RTP senders/receivers. This class
// maps that relationship so that "infos" can be obtained from SSRCs and tracks
// can be obtained from "infos".
class TrackMediaInfoMap {
 public:
  struct RtpSenderSignalInfo {
    scoped_refptr<MediaStreamTrackInterface> track;
    uint32_t ssrc = 0;
    int attachment_id = 0;
    MediaType media_type = MediaType::AUDIO;
  };

  struct RtpReceiverSignalInfo {
    scoped_refptr<MediaStreamTrackInterface> track;
    int attachment_id = 0;
    MediaType media_type = MediaType::AUDIO;
  };

  TrackMediaInfoMap() = default;
  TrackMediaInfoMap(ArrayView<const RtpSenderSignalInfo> senders,
                    ArrayView<const RtpReceiverSignalInfo> receivers,
                    ArrayView<const RtpParameters> receiver_parameters);

  // Takes ownership of the "infos".
  void Initialize(std::optional<VoiceMediaInfo> voice_media_info,
                  std::optional<VideoMediaInfo> video_media_info);

  const std::optional<VoiceMediaInfo>& voice_media_info() const {
    RTC_DCHECK(is_initialized_);
    return voice_media_info_;
  }
  const std::optional<VideoMediaInfo>& video_media_info() const {
    RTC_DCHECK(is_initialized_);
    return video_media_info_;
  }

  const VoiceSenderInfo* GetVoiceSenderInfoBySsrc(uint32_t ssrc) const;
  const VoiceReceiverInfo* GetVoiceReceiverInfoBySsrc(uint32_t ssrc) const;
  const VideoSenderInfo* GetVideoSenderInfoBySsrc(uint32_t ssrc) const;
  const VideoReceiverInfo* GetVideoReceiverInfoBySsrc(uint32_t ssrc) const;

  scoped_refptr<VideoTrackInterface> GetVideoTrack(
      const VideoSenderInfo& video_sender_info) const;
  scoped_refptr<VideoTrackInterface> GetVideoTrack(
      const VideoReceiverInfo& video_receiver_info) const;

  // TODO(hta): Remove this function, and redesign the callers not to need it.
  // It is not going to work if a track is attached multiple times, and
  // it is not going to work if a received track is attached as a sending
  // track (loopback).
  std::optional<int> GetAttachmentIdByTrack(
      const MediaStreamTrackInterface* track) const;
  // `media_type` is needed to distinguish between audio and video tracks
  // that might share the same SSRC (e.g. in loopback).
  std::optional<int> GetAttachmentIdBySsrc(uint32_t ssrc,
                                           MediaType media_type,
                                           bool is_sender) const;
  std::optional<std::string> GetTrackIdBySsrc(uint32_t ssrc,
                                              MediaType media_type,
                                              bool is_sender) const;

 private:
  bool is_initialized_ = false;
  std::optional<VoiceMediaInfo> voice_media_info_;
  std::optional<VideoMediaInfo> video_media_info_;
  // These maps map info objects to their corresponding tracks. They are always
  // the inverse of the maps above. One info object always maps to only one
  // track. The use of scoped_refptr<> here ensures the tracks outlive
  // TrackMediaInfoMap.
  std::map<const VideoSenderInfo*, scoped_refptr<VideoTrackInterface>>
      video_track_by_sender_info_;
  std::map<const VideoReceiverInfo*, scoped_refptr<VideoTrackInterface>>
      video_track_by_receiver_info_;

  // Thread safety: These maps are populated during construction (signaling
  // thread) and read during stats collection (worker thread).
  std::map<const MediaStreamTrackInterface*, int> attachment_id_by_track_;

  // Maps SSRC to Attachment ID/Track ID, split by media type to handle SSRC
  // reuse (e.g. same SSRC for Audio and Video on different processing chains)
  // and by direction to handle loopback (same SSRC for Sender and Receiver).
  std::map<uint32_t, int> audio_sender_attachment_id_by_ssrc_;
  std::map<uint32_t, int> video_sender_attachment_id_by_ssrc_;
  std::map<uint32_t, int> audio_receiver_attachment_id_by_ssrc_;
  std::map<uint32_t, int> video_receiver_attachment_id_by_ssrc_;
  std::map<uint32_t, std::string> audio_receiver_track_id_by_ssrc_;
  std::map<uint32_t, std::string> video_receiver_track_id_by_ssrc_;
  // These maps map SSRCs to the corresponding voice or video info objects.
  std::map<uint32_t, VoiceSenderInfo*> voice_info_by_sender_ssrc_;
  std::map<uint32_t, VoiceReceiverInfo*> voice_info_by_receiver_ssrc_;
  std::map<uint32_t, VideoSenderInfo*> video_info_by_sender_ssrc_;
  std::map<uint32_t, VideoReceiverInfo*> video_info_by_receiver_ssrc_;

  std::map<uint32_t, AudioTrackInterface*> local_audio_track_by_ssrc_;
  std::map<uint32_t, VideoTrackInterface*> local_video_track_by_ssrc_;
  std::map<uint32_t, AudioTrackInterface*> remote_audio_track_by_ssrc_;
  std::map<uint32_t, VideoTrackInterface*> remote_video_track_by_ssrc_;
  AudioTrackInterface* unsignaled_audio_track_ = nullptr;
  VideoTrackInterface* unsignaled_video_track_ = nullptr;
};

}  // namespace webrtc

#endif  // PC_TRACK_MEDIA_INFO_MAP_H_
