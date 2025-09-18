/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "video/timing/simulator/assembled_frame_simulator.h"

#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_base.h"
#include "modules/rtp_rtcp/include/receive_statistics.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "rtc_base/logging.h"

namespace webrtc {

namespace {

VideoReceiveStreamInterface::Config CreateConfig(uint32_t ssrc) {
  VideoReceiveStreamInterface::Config config(/*rtcp_send_transport=*/nullptr);
  config.rtp.remote_ssrc = ssrc;
  config.rtp.local_ssrc =
      ssrc + 1;  // Due to a RTC_DCHECK in rtp_video_stream_receiver2.cc.
  return config;
}

}  // namespace

AssembledFrameSimulator::AssembledFrameSimulator(
    Environment env,
    MetadataTracker& metadata_tracker,
    absl::AnyInvocable<void(std::unique_ptr<EncodedFrame>) const>
        encoded_frame_cb1,
    absl::AnyInvocable<void(std::unique_ptr<EncodedFrame>) const>
        encoded_frame_cb2)
    : env_(env),
      // TODO(brandtr): set ssrc here!
      video_receive_stream_config_(CreateConfig(1)),
      rtp_receive_statistics_(ReceiveStatistics::Create(&env_.clock())),
      rtp_video_stream_receiver2_(env_,
                                  TaskQueueBase::Current(),
                                  /*transport=*/this,
                                  /*rtt_stats=*/nullptr,
                                  /*packet_router=*/nullptr,
                                  &video_receive_stream_config_,
                                  rtp_receive_statistics_.get(),
                                  /*rtcp_packet_type_counter_observer=*/nullptr,
                                  /*rtcp_cname_callback=*/nullptr,
                                  /*nack_periodic_processor=*/nullptr,
                                  /*complete_frame_callback=*/this,
                                  /*frame_decryptor=*/nullptr,
                                  /*frame_transformer=*/nullptr),
      metadata_tracker_(metadata_tracker),
      encoded_frame_cb1_(std::move(encoded_frame_cb1)),
      encoded_frame_cb2_(std::move(encoded_frame_cb2)) {
  rtp_video_stream_receiver2_.StartReceive();
  RTC_CHECK(false) << "TODO(brandtr): Need to register the payload types likely";
}

AssembledFrameSimulator::~AssembledFrameSimulator() {
  rtp_video_stream_receiver2_.StopReceive();
}

void AssembledFrameSimulator::InsertPacket(RtpPacketReceived rtp_packet) {
  rtp_video_stream_receiver2_.OnRtpPacket(rtp_packet);
}

void AssembledFrameSimulator::OnCompleteFrame(
    std::unique_ptr<EncodedFrame> encoded_frame) {
  metadata_tracker_.OnAssembledFrame(*encoded_frame);
  auto encoded_frame_copy = std::make_unique<EncodedFrame>(*encoded_frame);
  encoded_frame_cb1_(std::move(encoded_frame));
  encoded_frame_cb2_(std::move(encoded_frame_copy));
}

}  // namespace webrtc