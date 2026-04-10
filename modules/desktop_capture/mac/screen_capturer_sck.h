/*
 *  Copyright (c) 2024 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_DESKTOP_CAPTURE_MAC_SCREEN_CAPTURER_SCK_H_
#define MODULES_DESKTOP_CAPTURE_MAC_SCREEN_CAPTURER_SCK_H_

#include <memory>

#include "modules/desktop_capture/desktop_capture_options.h"
#include "modules/desktop_capture/desktop_capturer.h"
#include "system_wrappers/include/clock.h"

namespace webrtc {

// Returns true if the ScreenCaptureKit capturer is available.
bool ScreenCapturerSckAvailable();

// Returns true if the ScreenCaptureKit capturer is available using
// SCContentSharingPicker for picking a generic source.
bool GenericCapturerSckWithPickerAvailable();

// A DesktopCapturer implementation that uses ScreenCaptureKit.
std::unique_ptr<DesktopCapturer> CreateScreenCapturerSck(
    const DesktopCaptureOptions& options,
    Clock& clock);

// Deprecated to avoid implicit use of real-time clock and encourage dependency
// injection for testing.
[[deprecated("Use the version that takes a Clock&")]]
inline std::unique_ptr<DesktopCapturer> CreateScreenCapturerSck(
    const DesktopCaptureOptions& options) {
  return CreateScreenCapturerSck(options, *Clock::GetRealTimeClock());
}

std::unique_ptr<DesktopCapturer> CreateGenericCapturerSck(
    const DesktopCaptureOptions& options,
    Clock& clock);

// Deprecated to avoid implicit use of real-time clock and encourage dependency
// injection for testing.
[[deprecated("Use the version that takes a Clock&")]]
inline std::unique_ptr<DesktopCapturer> CreateGenericCapturerSck(
    const DesktopCaptureOptions& options) {
  return CreateGenericCapturerSck(options, *Clock::GetRealTimeClock());
}

}  // namespace webrtc

#endif  // MODULES_DESKTOP_CAPTURE_MAC_SCREEN_CAPTURER_SCK_H_
