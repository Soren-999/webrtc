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
#include <string>
#include <vector>

#include "api/units/data_size.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"

namespace webrtc::video_frame_simulator {

class DecodabilitySimulator {
 public:
  struct Config {
    std::string name;
    std::string field_trials_string;
    // `FrameBuffer` configuration.
    int max_frame_buffer_size = 800;
    int max_frame_buffer_history = 1 << 13;
  };

  struct Frame {
    DataSize size = DataSize::Zero();

    // RTP header information.
    uint32_t rtp_timestamp = 0;
    uint32_t ssrc = 0;

    // Dependency descriptor information.
    int64_t frame_id = -1;

    // Packet timestamps.
    Timestamp first_packet_arrival = Timestamp::PlusInfinity();
    Timestamp last_packet_arrival = Timestamp::MinusInfinity();

    // Frame timestamps.
    // `assembled_timestamp` is when the frame was assembled from RTP packets.
    Timestamp assembled_timestamp = Timestamp::MinusInfinity();
    // `decodable_timestamp` is when the frame became part of the Decodable
    // frame graph. It is also a function of the received order only.
    Timestamp decodable_timestamp = Timestamp::MinusInfinity();

    bool operator<(const Frame& other) const {
      return frame_id < other.frame_id;
    }
  };
  struct Stream {
    uint32_t ssrc;
    std::vector<Frame> frames;

    bool operator<(const Stream& other) const { return ssrc < other.ssrc; }
  };
  struct Results {
    std::string name;
    std::vector<Stream> streams;
  };

  explicit DecodabilitySimulator(Config config);
  ~DecodabilitySimulator() = default;

  DecodabilitySimulator(const DecodabilitySimulator&) = delete;
  DecodabilitySimulator& operator=(const DecodabilitySimulator&) = delete;

  Results Simulate(const ParsedRtcEventLog& parsed_log) const;

 private:
  const Config config_;
};

}  // namespace webrtc::video_frame_simulator

#endif  // VIDEO_TIMING_SIMULATOR_DECODABILITY_SIMULATOR_H_
