/*
 *  Copyright (c) 2021 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_VIDEO_RENDER_RESOLUTION_H_
#define API_VIDEO_RENDER_RESOLUTION_H_

#include "absl/base/macros.h"
#include "api/video/resolution.h"

namespace webrtc {

using RenderResolution ABSL_DEPRECATE_AND_INLINE() = Resolution;

}  // namespace webrtc

#endif  // API_VIDEO_RENDER_RESOLUTION_H_
