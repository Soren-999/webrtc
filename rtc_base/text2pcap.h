/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef RTC_BASE_TEXT2PCAP_H_
#define RTC_BASE_TEXT2PCAP_H_

#include <cstdint>
#include <string>

#include "api/array_view.h"

namespace webrtc {

class Text2Pcap {
 public:
  // Dumps the packet in text2pcap format, returning the formatted string.
  static std::string Dump(bool outbound,
                          ArrayView<const uint8_t> payload,
                          int64_t timestamp_ms);
};

}  // namespace webrtc

#endif  // RTC_BASE_TEXT2PCAP_H_
