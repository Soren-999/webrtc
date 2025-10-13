/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_TIMING_SIMULATOR_RENDERING_SIMULATOR_H_
#define VIDEO_TIMING_SIMULATOR_RENDERING_SIMULATOR_H_

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "api/environment/environment.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "logging/rtc_event_log/rtc_event_log_parser.h"
#include "modules/video_coding/timing/timing.h"

namespace webrtc::video_timing_simulator {

class RenderingSimulator {
 public:
  struct Config {
    using VideoTimingFactory =
        std::function<std::unique_ptr<VCMTiming>(Environment)>;

    std::string name;
    std::string field_trials_string;
    VideoTimingFactory video_timing_factory = [](Environment env) {
      return std::make_unique<VCMTiming>(&env.clock(), env.field_trials());
    };

    // `VideoStreamBufferController` configuration.
    TimeDelta max_wait_for_keyframe = TimeDelta::Seconds(10);
    TimeDelta max_wait_for_frame = TimeDelta::Seconds(1);
    TimeDelta render_delay = TimeDelta::Millis(10);
  };
  struct Frame {
    DataSize size = DataSize::Zero();

    // RTP header information.
    uint8_t payload_type = 0;
    // TODO(brandtr): Figure out how to get RTP seq num at this level.
    // uint16_t first_rtp_seq_num;
    // uint16_t last_rtp_seq_num;
    uint32_t rtp_timestamp = 0;
    uint32_t ssrc = 0;

    // Dependency descriptor information.
    int64_t frame_id = -1;
    int64_t spatial_id = -1;
    int64_t temporal_id = -1;
    int num_references = -1;

    // Packet timestamps.
    Timestamp first_packet_arrival = Timestamp::PlusInfinity();
    Timestamp last_packet_arrival = Timestamp::MinusInfinity();

    // Frame timestamps.
    // `assembled_timestamp` is when the frame was assembled from RTP packets.
    Timestamp assembled_timestamp = Timestamp::MinusInfinity();
    // `decoded_timestamp` is the truly decoded
    Timestamp decoded_timestamp = Timestamp::MinusInfinity();
    // `rendered_timestamp` is when rendered.
    Timestamp rendered_timestamp = Timestamp::MinusInfinity();

    // VSBC stuff.
    int frames_dropped = 0;
    TimeDelta jitter_buffer_minimum_delay = TimeDelta::MinusInfinity();
    TimeDelta jitter_buffer_target_delay = TimeDelta::MinusInfinity();
    TimeDelta jitter_buffer_delay = TimeDelta::MinusInfinity();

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

  explicit RenderingSimulator(Config config);
  ~RenderingSimulator() = default;

  RenderingSimulator(const RenderingSimulator&) = delete;
  RenderingSimulator& operator=(const RenderingSimulator&) = delete;

  Results Simulate(const ParsedRtcEventLog& parsed_log) const;

 private:
  const Config config_;
};

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_RENDERING_SIMULATOR_H_
