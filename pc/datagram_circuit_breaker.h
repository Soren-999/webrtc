/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef PC_DATAGRAM_CIRCUIT_BREAKER_H_
#define PC_DATAGRAM_CIRCUIT_BREAKER_H_

#include <cstddef>

#include "api/transport/network_types.h"
#include "api/units/timestamp.h"

namespace webrtc {

// Abstract interface for a circuit breaker used with DatagramConnectionInternal
// to prevent sending when congestion is detected.
//
// Implementations can use any congestion control algorithm (e.g.,
// loss-based BWE v2, some version of delay-based BWE, or si=omething else).
//
// Usage:
//   - Call AllowSend() for every packet the app tries to send. It records the
//     attempted send for rate tracking and returns whether the packet should
//     actually be transmitted.
//   - Call OnTransportFeedback() when packet feedback for CC arrives.
//   - Query IsTripped() to check the current state.
class DatagramCircuitBreaker {
 public:
  virtual ~DatagramCircuitBreaker() = default;

  // Records an attempted send and returns whether the packet should be sent.
  // Implementations use this to track the app's send rate and evaluate
  // trip/recovery conditions.
  virtual bool AllowSend(size_t packet_size_bytes, Timestamp now) = 0;

  // Called when transport feedback is received. Implementations use this to
  // update their congestion estimate.
  virtual void OnTransportFeedback(
      const TransportPacketsFeedback& feedback) = 0;

  // Returns true if the circuit breaker is currently tripped (dropping
  // packets).
  virtual bool IsTripped() const = 0;
};

}  // namespace webrtc

#endif  // PC_DATAGRAM_CIRCUIT_BREAKER_H_
