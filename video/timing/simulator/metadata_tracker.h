/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef VIDEO_TIMING_SIMULATOR_METADATA_TRACKER_H_
#define VIDEO_TIMING_SIMULATOR_METADATA_TRACKER_H_

#include <cstdint>
#include <vector>

#include "absl/container/flat_hash_map.h"
#include "absl/container/inlined_vector.h"
#include "api/video/encoded_frame.h"
#include "api/video/video_frame.h"

namespace webrtc {

struct FrameMetadata {
  DataSize size;

  // RTP header information.
  uint16_t first_rtp_seq_num;
  uint16_t last_rtp_seq_num;
  uint32_t rtp_timestamp;
  uint32_t ssrc;

  // Dependency descriptor information.
  int64_t frame_id;
  int64_t spatial_id;
  int64_t temporal_id;
  absl::InlinedVector<int64_t, 5> references;

  // Jitter buffering (assembly/continuity/decodability) information.
  Timestamp first_packet_arrival = Timestamp::MinusInfinity();
  Timestamp last_packet_arrival = Timestamp::PlusInfinity();
  // `assembled_timestamp` is when the frame was assembled from RTP packets.
  // This is a function of the received order only.
  Timestamp assembled_timestamp = Timestamp::MinusInfinity();
  // `continuous_timestamp` is when the frame became part of the continuous
  // frame graph. It is also a function of the received order only.
  Timestamp continuous_timestamp = Timestamp::MinusInfinity();
  // `decodable_timestamp` is when the frame became decodable, that is, next
  // in line to actually be decoded. This is a function of fast-fowarding
  // in the frame DAG, and thus depends on the `VCMTiming` render_timestamps
  // and the fast-forwarding logic.
  Timestamp decodable_timestamp = Timestamp::MinusInfinity();
  // `decoded_timestamp` is the truly decoded
  Timestamp decoded_timestamp = Timestamp::MinusInfinity();
  // `rendered_timestamp` is when rendered.
  Timestamp rendered_timestamp = Timestamp::MinusInfinity();

  // VCMTiming state, at the time of the frame.
  // current_delay, target_delay, jitter_delay, min_playout_delay_,
  // render_delay.
};

struct FeedbackMetadata {
  // timeout
  // keyframe request
  // nack...?
};

// Thread compatible.
class MetadataTracker {
 public:
  MetadataTracker() = default;
  ~MetadataTracker() = default;

  MetadataTracker(const MetadataTracker&) = delete;
  MetadataTracker& operator=(const MetadataTracker&) = delete;

  // TODO(brandtr): Thread checkers? Thread compatible?
  // Pipeline recording here:
  void OnAssembledFrame(const EncodedFrame& assembled_frame) {}
  void OnDecodableFrame(const EncodedFrame& decodable_frame) {}
  void OnDecodedFrame(const EncodedFrame& decoded_frame) {}
  void OnRenderedFrame(const VideoFrame& rendered_frame) {}

  // TODO(brandtr): Jitter buffer stats stuff.

  // Thread compatible: the getter is const.
  std::vector<FrameMetadata> GetFrameMetadata() const { return {}; }
  std::vector<FeedbackMetadata> GetFeedbackMetadata() const { return {}; }

 private:
  absl::flat_hash_map</*frame_id*/ int64_t, FrameMetadata> frame_metadatas_;
  // Something about FeedbackData here?
};

}  // namespace webrtc

#endif  // VIDEO_TIMING_SIMULATOR_METADATA_TRACKER_H_
