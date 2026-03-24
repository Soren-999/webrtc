/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef PC_CIRCUIT_BREAKER_H_
#define PC_CIRCUIT_BREAKER_H_

#include <vector>

#include "api/array_view.h"
#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/data_size.h"
#include "api/units/timestamp.h"

namespace webrtc {

class CircuitBreaker {
 public:
  enum class State { kClosed, kOpen, kHalfOpen };

  class Observer {
   public:
    virtual ~Observer() = default;
    virtual void OnCircuitBreakerStateChanged(State new_state) = 0;
    virtual void OnCircuitBreakerOveruseWarning() = 0;
  };

  virtual ~CircuitBreaker() = default;

  virtual State GetState() const = 0;

  virtual bool ShouldDropPacket(DataSize packet_size, Timestamp now) = 0;

  // Called on each batch of packet feedback from the remote.
  virtual void OnFeedback(ArrayView<const PacketResult> results,
                          Timestamp now) = 0;
};

}  // namespace webrtc
#endif  // PC_CIRCUIT_BREAKER_H_
