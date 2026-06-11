/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef PC_SFRAME_ENCRYPTOR_PROXY_H_
#define PC_SFRAME_ENCRYPTOR_PROXY_H_

#include <cstdint>
#include <span>

#include "api/rtc_error.h"
#include "api/sframe/sframe_encryptor_interface.h"
#include "pc/proxy.h"

namespace webrtc {

BEGIN_PRIMARY_PROXY_MAP(SframeEncryptor)
PROXY_PRIMARY_THREAD_DESTRUCTOR()
PROXY_METHOD2(RTCError, SetEncryptionKey, uint64_t, std::span<const uint8_t>)
END_PROXY_MAP(SframeEncryptor)

}  // namespace webrtc

#endif  // PC_SFRAME_ENCRYPTOR_PROXY_H_
