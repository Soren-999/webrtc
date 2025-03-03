/*
 *  Copyright 2025 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef P2P_DTLS_DTLS_STUN_PIGGYBACK_CALLBACKS_H_
#define P2P_DTLS_DTLS_STUN_PIGGYBACK_CALLBACKS_H_

#include <optional>
#include <utility>

#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/transport/stun.h"

namespace cricket {

struct DtlsStunPiggybackCallbacks {
  // Function invoked when sending a `request-type` (e.g. STUN_BINDING_REQUEST).
  // Returns a pair of data that will be sent:
  // - an optional DTLS_IN_STUN attribute
  // - an optional DTLS_IN_STUN_ACK attribute
  absl::AnyInvocable<std::pair<std::optional<absl::string_view>,
                               std::optional<absl::string_view>>(
      /* request-type */ StunMessageType)>
      send_data;

  // Function invoked when receiving a STUN_BINDING { REQUEST / RESPONSE }
  // contains the (nullable) DTLS_IN_STUN and DTLS_IN_STUN_ACK attributes.
  absl::AnyInvocable<void(
      const StunByteStringAttribute* /* DTLS_IN_STUN */,
      const StunByteStringAttribute* /* DTLS_IN_STUN_ACK */)>
      recv_data;
};

}  // namespace cricket

#endif  // P2P_DTLS_DTLS_STUN_PIGGYBACK_CALLBACKS_H_
