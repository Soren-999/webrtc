/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/desktop_capture/desktop_frame_texture.h"

#if defined(WEBRTC_WIN)
#include <windows.h>
#endif

namespace webrtc {

#if defined(WEBRTC_WIN)
const FrameTexture::Handle FrameTexture::kInvalidHandle = INVALID_HANDLE_VALUE;
#else
const FrameTexture::Handle FrameTexture::kInvalidHandle = -1;
#endif

FrameTexture::FrameTexture(Handle handle) : handle_(handle) {}
FrameTexture::~FrameTexture() = default;

}  // namespace webrtc
