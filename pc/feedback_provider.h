/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef PC_FEEDBACK_PROVIDER_H_
#define PC_FEEDBACK_PROVIDER_H_

#include <cstdint>
#include <vector>

#include "api/array_view.h"
#include "api/transport/network_types.h"
#include "api/units/timestamp.h"

namespace webrtc {

class FeedbackProvider {
 public:
  virtual ~FeedbackProvider() = default;

  // Sender side: called just before the packet is sent to the wire.
  // The implementation extracts protocol-specific identifiers from the raw
  // packet bytes (e.g., SSRC and sequence number for RTP).
  virtual void OnPacketSent(ArrayView<const uint8_t> packet,
                            Timestamp send_time) = 0;

  // Sender side: called for every incoming feedback packet.
  // If the packet is a congestion-control feedback message, parse it,
  // produce PacketResults, and return them (packet is CONSUMED).
  // Otherwise return empty (caller should forward the packet to the app).
  virtual std::vector<PacketResult> OnFeedbackReceived(
      ArrayView<const uint8_t> packet,
      Timestamp now) = 0;

  // Receiver side: called for each arriving packet (after decrypt).
  // Records packet metadata and may trigger sending feedback
  // via the callback provided at construction.
  virtual void OnPacketReceived(ArrayView<const uint8_t> packet,
                                Timestamp now) = 0;
};

}  // namespace webrtc
#endif  // PC_FEEDBACK_PROVIDER_H_
