/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_TIMING_SIMULATOR_RECEIVER_H_
#define VIDEO_TIMING_SIMULATOR_RECEIVER_H_

#include <cstdint>

#include "absl/base/nullability.h"
#include "call/rtp_packet_sink_interface.h"
#include "call/rtx_receive_stream.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "video/timing/simulator/assembler.h"
#include "video/timing/simulator/rtp_packet_simulator.h"

namespace webrtc::video_timing_simulator {

// The `Receiver` takes a sequence of muxed `RtpPacketReceived`s (video + RTX)
// and produces a sequence de-capsulated `RtpPacketReceived`s (video only).
class Receiver {
 public:
  Receiver(uint32_t ssrc, uint32_t rtx_ssrc, Assembler* absl_nonnull assembler);
  ~Receiver();

  void InsertSimulatedPacket(
      const RtpPacketSimulator::SimulatedPacket& simulated_packet);
  void InsertVideoPacket(const RtpPacketReceived& rtp_packet);
  void InsertRtxPacket(const RtpPacketReceived& rtp_packet);

 private:
  class AssemblerAdapter : public RtpPacketSinkInterface {
   public:
    explicit AssemblerAdapter(Assembler* absl_nonnull assembler)
        : assembler_(*assembler) {}
    ~AssemblerAdapter() override = default;

    void OnRtpPacket(const RtpPacketReceived& rtp_packet) override {
      assembler_.InsertPacket(rtp_packet);
    }

   private:
    Assembler& assembler_;
  };

  const uint32_t ssrc_;
  const uint32_t rtx_ssrc_;
  AssemblerAdapter adapter_;
  RtxReceiveStream rtx_receive_stream_;
};

}  // namespace webrtc::video_timing_simulator

#endif  // VIDEO_TIMING_SIMULATOR_RECEIVER_H_
