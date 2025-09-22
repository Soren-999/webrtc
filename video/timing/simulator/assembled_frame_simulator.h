/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef VIDEO_TIMING_SIMULATOR_ASSEMBLED_FRAME_SIMULATOR_H_
#define VIDEO_TIMING_SIMULATOR_ASSEMBLED_FRAME_SIMULATOR_H_

#include <memory>
#include <set>

#include "api/array_view.h"
#include "api/call/transport.h"
#include "api/sequence_checker.h"
#include "call/video_receive_stream.h"
#include "modules/rtp_rtcp/include/receive_statistics.h"
#include "video/rtp_video_stream_receiver2.h"

namespace webrtc {

class AssembledFrameEvents {
 public:
  virtual ~AssembledFrameEvents() = default;
  virtual void OnAssembledFrame(const EncodedFrame& frame) = 0;
};

// The `AssembledFrameSimulator` takes a sequence of `RtpPacketReceived`s
// (belonging to the same SSRC), and produces a sequence of assembled
// `EncodedFrame`s. This is done by calling the internal
// `RtpVideoStreamReceiver2`.
class AssembledFrameSimulator
    : public Transport,
      public RtpVideoStreamReceiver2::OnCompleteFrameCallback {
 public:
  AssembledFrameSimulator(Environment env,
                          uint32_t ssrc,
                          AssembledFrameEvents* absl_nonnull observer,
                          absl::AnyInvocable<void(std::unique_ptr<EncodedFrame>)
                                                 const> encoded_frame_cb);
  ~AssembledFrameSimulator();

  AssembledFrameSimulator(const AssembledFrameSimulator&) = delete;
  AssembledFrameSimulator& operator=(const AssembledFrameSimulator&) = delete;

  // Inserts `rtp_packet` into the buffer, and will call `encoded_frame_cb` if
  // it resulted in an assembled frame.
  void InsertPacket(const RtpPacketReceived& rtp_packet);
  // Lets the `RtpVideoStreamReceiver2` know that `frame_id` has been decoded.
  void OnDecodedFrameId(int64_t frame_id);

  // Implements `Transport` (trivially).
  bool SendRtp(ArrayView<const uint8_t>, const PacketOptions&) override;
  bool SendRtcp(ArrayView<const uint8_t>, const PacketOptions&) override;

  // Implements `RtpVideoStreamReceiver2::OnCompleteFrameCallback`.
  // Called when a frame has been assembled by `RtpVideoStreamReceiver2`.
  void OnCompleteFrame(std::unique_ptr<EncodedFrame> encoded_frame) override;

 private:
  // Environment.
  Environment env_;
  SequenceChecker sequence_checker_;
  const uint32_t ssrc_;

  // Worker objects.
  const VideoReceiveStreamInterface::Config video_receive_stream_config_
      RTC_GUARDED_BY(sequence_checker_);
  std::unique_ptr<ReceiveStatistics> rtp_receive_statistics_
      RTC_GUARDED_BY(sequence_checker_);
  std::set<uint8_t> registered_payload_types_ RTC_GUARDED_BY(sequence_checker_);
  RtpVideoStreamReceiver2 rtp_video_stream_receiver2_
      RTC_GUARDED_BY(sequence_checker_);

  // Outputs.
  AssembledFrameEvents& observer_;
  const absl::AnyInvocable<void(std::unique_ptr<EncodedFrame>) const>
      encoded_frame_cb_ RTC_GUARDED_BY(sequence_checker_);
};

}  // namespace webrtc

#endif  // VIDEO_TIMING_SIMULATOR_ASSEMBLED_FRAME_SIMULATOR_H_
