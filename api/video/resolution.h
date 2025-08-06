/*
 *  Copyright (c) 2022 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_VIDEO_RESOLUTION_H_
#define API_VIDEO_RESOLUTION_H_

#include <utility>

#include "rtc_base/system/rtc_export.h"

namespace webrtc {

// A class representing a video resolution in pixels.
class RTC_EXPORT Resolution {
 public:
  constexpr Resolution() = default;
  constexpr Resolution(int width, int height) : width(width), height(height) {}

  Resolution(const Resolution&) = default;
  Resolution& operator=(const Resolution&) = default;

  friend constexpr bool operator==(const Resolution&,
                                   const Resolution&) = default;

  constexpr bool Valid() const { return Width() > 0 && Height() > 0; }

  constexpr int Width() const { return width; }
  constexpr int Height() const { return height; }

  void SetWidth(int value) { width = value; }
  void SetHeight(int value) { height = value; }

  constexpr int PixelCount() const { return width * height; }
  constexpr std::pair<int, int> ToPair() const { return {width, height}; }

 public:
  // TODO(danilchap): Move the members into the private section when
  // chromium is updated to use accessors.
  int width = 0;
  int height = 0;
};

}  // namespace webrtc

#endif  // API_VIDEO_RESOLUTION_H_
