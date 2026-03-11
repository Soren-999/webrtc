/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef PC_TEST_MOCK_SFRAME_ENABLEMENT_DELEGATE_H_
#define PC_TEST_MOCK_SFRAME_ENABLEMENT_DELEGATE_H_

#include "api/rtc_error.h"
#include "pc/sframe_enablement_delegate.h"
#include "test/gmock.h"

namespace webrtc {

class MockSframeEnablementDelegate : public SframeEnablementDelegate {
 public:
  MOCK_METHOD(RTCError, TryToEnableSframe, (), (override));
};

}  // namespace webrtc

#endif  // PC_TEST_MOCK_SFRAME_ENABLEMENT_DELEGATE_H_
