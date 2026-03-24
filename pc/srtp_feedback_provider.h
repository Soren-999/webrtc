/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef PC_SRTP_FEEDBACK_PROVIDER_H_
#define PC_SRTP_FEEDBACK_PROVIDER_H_

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <vector>

#include "api/array_view.h"
#include "api/environment/environment.h"
#include "api/transport/network_types.h"
#include "api/units/data_size.h"
#include "api/units/timestamp.h"
#include "modules/remote_bitrate_estimator/congestion_control_feedback_generator.h"
#include "modules/rtp_rtcp/source/rtcp_packet.h"
#include "pc/feedback_provider.h"

namespace webrtc {

class SrtpFeedbackProvider : public FeedbackProvider {
 public:
  SrtpFeedbackProvider(
      const Environment& env,
      std::function<void(std::vector<std::unique_ptr<rtcp::RtcpPacket>>)>
          rtcp_send_callback);
  ~SrtpFeedbackProvider() override = default;

  // Sender side: called just before the RTP packet is sent to the wire.
  // Parses SSRC and RTP sequence number from the raw RTP header to record
  // sent packet metadata for later correlation with incoming feedback.
  void OnPacketSent(ArrayView<const uint8_t> packet,
                    Timestamp send_time) override;

  // Sender side: called for every incoming RTCP packet.
  // If the packet is RFC 8888 CongestionControlFeedback (PT=205, FMT=11),
  // parse it, produce PacketResults, and return them (packet is CONSUMED).
  // Otherwise return empty (caller should forward the RTCP to the app).
  std::vector<PacketResult> OnFeedbackReceived(ArrayView<const uint8_t> packet,
                                               Timestamp now) override;

  // Receiver side: called for each arriving RTP packet (after SRTP decrypt).
  // Parses the raw bytes into an RtpPacketReceived, records arrival metadata,
  // and may trigger sending RFC 8888 RTCP feedback via the callback provided
  // at construction.
  void OnPacketReceived(ArrayView<const uint8_t> packet,
                        Timestamp now) override;

 private:
  struct SentInfo {
    Timestamp send_time;
    DataSize size;
    int64_t sequence_number;
  };

  static constexpr size_t kMaxTracked = 1000;
  std::map<std::pair<uint32_t, uint16_t>, SentInfo> sent_packets_;
  int64_t next_sequence_number_ = 0;

  CongestionControlFeedbackGenerator feedback_generator_;
};

}  // namespace webrtc
#endif  // PC_SRTP_FEEDBACK_PROVIDER_H_
