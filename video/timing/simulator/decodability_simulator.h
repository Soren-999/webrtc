/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_TIMING_SIMULATOR_DECODABILITY_SIMULATOR_H_
#define VIDEO_TIMING_SIMULATOR_DECODABILITY_SIMULATOR_H_

#include <cstdint>
#include <vector>

#include "api/units/data_size.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"

namespace webrtc::video_timing_simulator {

// The `DecodabilitySimulator` takes an `ParsedRtcEventLog` and produces a
// sequence of metadata about decodable frames that were contained in the log.
class DecodabilitySimulator {
 public:
  // Metadata about a single frame.
  struct Frame {
    DataSize size = DataSize::Zero();

    // RTP header information.
    int payload_type = 0;
    uint32_t rtp_timestamp = 0;
    uint32_t ssrc = 0;

    // Dependency descriptor information.
    int64_t frame_id = -1;
    bool is_keyframe = false;

    // Packet timestamps.
    Timestamp first_packet_arrival = Timestamp::PlusInfinity();
    Timestamp last_packet_arrival = Timestamp::MinusInfinity();

    // Frame timestamps.
    Timestamp assembled_timestamp = Timestamp::MinusInfinity();
    Timestamp decodable_timestamp = Timestamp::MinusInfinity();

    bool operator<(const Frame& other) const {
      return frame_id < other.frame_id;
    }
  };

  // Metadata for all frames in a stream, as identified by its SSRC.
  struct Stream {
    uint32_t ssrc = 0;
    Timestamp first_assembled_frame_timestamp = Timestamp::PlusInfinity();
    std::vector<Frame> frames;

    bool operator<(const Stream& other) const {
      return (first_assembled_frame_timestamp <
              other.first_assembled_frame_timestamp) &&
             (ssrc < other.ssrc);
    }
    bool IsEmpty() const { return frames.empty(); }
  };

  // Metadata for all streams in the log.
  struct Results {
    std::vector<Stream> streams;
  };

  DecodabilitySimulator() = default;
  ~DecodabilitySimulator() = default;

  DecodabilitySimulator(const DecodabilitySimulator&) = delete;
  DecodabilitySimulator& operator=(const DecodabilitySimulator&) = delete;

  Results Simulate(const ParsedRtcEventLog& parsed_log) const;
};

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_DECODABILITY_SIMULATOR_H_
