/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_RTP_RTCP_SOURCE_SFRAME_RTP_PACKET_RECEIVED_H_
#define MODULES_RTP_RTCP_SOURCE_SFRAME_RTP_PACKET_RECEIVED_H_

#include "modules/rtp_rtcp/source/rtp_packet_received.h"
#include "modules/rtp_rtcp/source/sframe_descriptor.h"

namespace webrtc {

// An RtpPacketReceived whose 1-byte SFrame payload descriptor has already been
// parsed and stripped from the payload.  Carries the parsed SFrameDescriptor
// alongside the packet so the SFramePacketBuffer can use S/E/T bits for
// assembly without re-parsing.
class SframeRtpPacketReceived : public RtpPacketReceived {
 public:
  SframeRtpPacketReceived(const RtpPacketReceived& packet,
                          const SFrameDescriptor& descriptor)
      : RtpPacketReceived(packet), descriptor_(descriptor) {}

  const SFrameDescriptor& descriptor() const { return descriptor_; }

 private:
  SFrameDescriptor descriptor_;
};

}  // namespace webrtc

#endif  // MODULES_RTP_RTCP_SOURCE_SFRAME_RTP_PACKET_RECEIVED_H_
