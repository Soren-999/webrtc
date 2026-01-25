/*
 *  Copyright (c) 2016 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/desktop_capture/test_utils.h"

#include <cstdint>
#include <cstring>

#include "base/containers/span.h"
#include "base/numerics/safe_conversions.h"
#include "modules/desktop_capture/desktop_frame.h"
#include "modules/desktop_capture/desktop_geometry.h"
#include "rtc_base/checks.h"

namespace webrtc {

void ClearDesktopFrame(DesktopFrame* frame) {
  RTC_DCHECK(frame);
  base::span<uint8_t> data = *frame;
  for (int i = 0; i < frame->size().height(); i++) {
    memset(data.data(), 0,
           frame->size().width() * DesktopFrame::kBytesPerPixel);
    data = data.subspan(base::checked_cast<size_t>(frame->stride()));
  }
}

bool DesktopFrameDataEquals(const DesktopFrame& left,
                            const DesktopFrame& right) {
  if (!left.size().equals(right.size())) {
    return false;
  }

  base::span<const uint8_t> left_array = left;
  base::span<const uint8_t> right_array = right;
  for (int i = 0; i < left.size().height(); i++) {
    if (memcmp(left_array.data(), right_array.data(),
               DesktopFrame::kBytesPerPixel * left.size().width()) != 0) {
      return false;
    }
    left_array = left_array.subspan(base::checked_cast<size_t>(left.stride()));
    right_array =
        right_array.subspan(base::checked_cast<size_t>(right.stride()));
  }

  return true;
}

}  // namespace webrtc
