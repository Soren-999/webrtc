/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef PC_SFRAME_ENABLEMENT_DELEGATE_H_
#define PC_SFRAME_ENABLEMENT_DELEGATE_H_

#include "api/rtc_error.h"

namespace webrtc {

// Internal delegate for SFrame enablement coordination between
// senders/receivers and their transceiver.
class SframeEnablementDelegate {
 public:
  virtual ~SframeEnablementDelegate() = default;
  // Called by sender/receiver when SFrame is being enabled.
  // Returns OK if SFrame was successfully enabled or was already enabled.
  // Returns INVALID_MODIFICATION if SFrame cannot be enabled
  // (e.g., a negotiation has already completed without SFrame).
  virtual RTCError TryToEnableSframe() = 0;
};

}  // namespace webrtc

#endif  // PC_SFRAME_ENABLEMENT_DELEGATE_H_
