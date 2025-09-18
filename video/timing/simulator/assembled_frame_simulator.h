/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef VIDEO_VIDEO_TIMING_SIMULATOR_ASSEMBLED_FRAME_SIMULATOR_H_
#define VIDEO_VIDEO_TIMING_SIMULATOR_ASSEMBLED_FRAME_SIMULATOR_H_

#include "api/array_view.h"
#include "api/call/transport.h"
#include "call/video_receive_stream.h"
#include "modules/rtp_rtcp/include/receive_statistics.h"
#include "video/rtp_video_stream_receiver2.h"
#include "video/timing/simulator/metadata_tracker.h"

namespace webrtc {

class AssembledFrameSimulator
    : public Transport,
      public RtpVideoStreamReceiver2::OnCompleteFrameCallback {
 public:
  AssembledFrameSimulator(Environment env,
                          MetadataTracker& metadata_tracker,
                          absl::AnyInvocable<void(std::unique_ptr<EncodedFrame>)
                                                 const> encoded_frame_cb1,
                          absl::AnyInvocable<void(std::unique_ptr<EncodedFrame>)
                                                 const> encoded_frame_cb2);
  ~AssembledFrameSimulator();

  AssembledFrameSimulator(const AssembledFrameSimulator&) = delete;
  AssembledFrameSimulator& operator=(const AssembledFrameSimulator&) = delete;

  void InsertPacket(RtpPacketReceived rtp_packet);

  // Implements `Transport`.
  bool SendRtp(ArrayView<const uint8_t>, const PacketOptions&) override {
    return true;
  }
  bool SendRtcp(ArrayView<const uint8_t>, const PacketOptions&) override {
    return true;
  }

  // Implements `RtpVideoStreamReceiver2::OnCompleteFrameCallback`.
  void OnCompleteFrame(std::unique_ptr<EncodedFrame> encoded_frame) override;

 private:
  Environment env_;

  VideoReceiveStreamInterface::Config video_receive_stream_config_;
  std::unique_ptr<ReceiveStatistics> rtp_receive_statistics_;
  RtpVideoStreamReceiver2 rtp_video_stream_receiver2_;
  MetadataTracker& metadata_tracker_;
  const absl::AnyInvocable<void(std::unique_ptr<EncodedFrame>) const>
      encoded_frame_cb1_;
  const absl::AnyInvocable<void(std::unique_ptr<EncodedFrame>) const>
      encoded_frame_cb2_;
};

}  // namespace webrtc

#endif  // VIDEO_VIDEO_TIMING_SIMULATOR_ASSEMBLED_FRAME_SIMULATOR_H_
