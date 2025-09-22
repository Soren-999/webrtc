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

#include <memory>
#include <utility>

#include "api/rtp_parameters.h"
#include "api/sequence_checker.h"
#include "api/video/video_codec_type.h"
#include "modules/rtp_rtcp/include/receive_statistics.h"
#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "rtc_base/logging.h"

namespace webrtc {

namespace {

VideoReceiveStreamInterface::Config CreateVideoReceiveStreamConfig(
    uint32_t ssrc) {
  VideoReceiveStreamInterface::Config config(/*rtcp_send_transport=*/nullptr);
  config.rtp.remote_ssrc = ssrc;
  // Not actually used, but we need to set it due to an RTC_DCHECK in
  // rtp_video_stream_receiver2.cc.
  config.rtp.local_ssrc = ssrc + 1;
  return config;
}

}  // namespace

AssembledFrameSimulator::AssembledFrameSimulator(
    Environment env,
    uint32_t ssrc,
    AssembledFrameEvents* absl_nonnull observer,
    absl::AnyInvocable<void(std::unique_ptr<EncodedFrame>) const>
        encoded_frame_cb)
    : env_(env),
      ssrc_(ssrc),
      video_receive_stream_config_(CreateVideoReceiveStreamConfig(ssrc_)),
      rtp_receive_statistics_(
          ReceiveStatistics::CreateThreadCompatible(&env_.clock())),
      rtp_video_stream_receiver2_(env_,
                                  /*current_queue=*/nullptr,
                                  /*transport=*/this,  // Set due to RTC_DCHECK.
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
      observer_(*observer),
      encoded_frame_cb_(std::move(encoded_frame_cb)) {
  rtp_video_stream_receiver2_.StartReceive();
}

AssembledFrameSimulator::~AssembledFrameSimulator() {
  rtp_video_stream_receiver2_.StopReceive();
}

void AssembledFrameSimulator::InsertPacket(
    const RtpPacketReceived& rtp_packet) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  // Register any unseen payload types as generic codec with raw packetization.
  uint8_t payload_type = rtp_packet.PayloadType();
  if (registered_payload_types_.find(payload_type) ==
      registered_payload_types_.end()) {
    CodecParameterMap unused_map_;
    rtp_video_stream_receiver2_.AddReceiveCodec(
        payload_type, VideoCodecType::kVideoCodecGeneric, unused_map_,
        /*raw_payload=*/true);
    registered_payload_types_.insert(payload_type);
  }
  rtp_video_stream_receiver2_.OnRtpPacket(rtp_packet);
}

void AssembledFrameSimulator::OnDecodedFrameId(int64_t frame_id) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  rtp_video_stream_receiver2_.FrameDecoded(frame_id);
}

// This interface would be used by `rtp_video_stream_receiver2_` for sending
// NACKs, but we don't need/want that on this simulated receiver side.
bool AssembledFrameSimulator::SendRtp(ArrayView<const uint8_t>,
                                      const PacketOptions&) {
  return true;
}

bool AssembledFrameSimulator::SendRtcp(ArrayView<const uint8_t>,
                                       const PacketOptions&) {
  return true;
}

void AssembledFrameSimulator::OnCompleteFrame(
    std::unique_ptr<EncodedFrame> encoded_frame) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  RTC_LOG(LS_VERBOSE) << "Assembled frame: ssrc=" << ssrc_
                      << ", frame_id=" << encoded_frame->Id()
                      << ", keyframe=" << encoded_frame->is_keyframe() << ", @"
                      << env_.clock().TimeInMilliseconds();
  observer_.OnAssembledFrame(*encoded_frame);
  encoded_frame_cb_(std::move(encoded_frame));
}

}  // namespace webrtc
