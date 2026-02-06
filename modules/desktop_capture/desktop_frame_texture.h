/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_DESKTOP_CAPTURE_DESKTOP_FRAME_TEXTURE_H_
#define MODULES_DESKTOP_CAPTURE_DESKTOP_FRAME_TEXTURE_H_

#include <memory>

#include "rtc_base/system/rtc_export.h"

#if defined(WEBRTC_WIN)
typedef void* HANDLE;
#endif

namespace webrtc {

class DesktopFrame;

// FrameTexture is a base class for platform-specific texture handles. It stores
// the handle but does not contain any logic to allocate or destroy it. Derived
// classes should implement those methods.
class RTC_EXPORT FrameTexture {
 public:
#if defined(WEBRTC_WIN)
  typedef HANDLE Handle;
  static const Handle kInvalidHandle;
#else
  typedef int Handle;
  static const Handle kInvalidHandle;
#endif
  // Platform-specific handle of the texture.
  Handle handle() const { return handle_; }

  virtual ~FrameTexture() {}
  virtual std::unique_ptr<DesktopFrame> CreateDesktopFrameFromTexture() = 0;
  virtual bool CopyToNewTexture(Handle new_texture_handle) = 0;

  FrameTexture(const FrameTexture&) = delete;
  FrameTexture& operator=(const FrameTexture&) = delete;

 protected:
  explicit FrameTexture(Handle handle);

  Handle handle_;
};

}  // namespace webrtc

#endif  // MODULES_DESKTOP_CAPTURE_DESKTOP_FRAME_TEXTURE_H_
