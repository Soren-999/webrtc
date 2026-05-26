/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_RTP_HEADER_EXTENSION_ID_H_
#define API_RTP_HEADER_EXTENSION_ID_H_

#include <cstdint>

#include "absl/strings/str_format.h"
#include "rtc_base/checks.h"
#include "rtc_base/strong_alias.h"

namespace webrtc {

// This class represents the ID of an RTP header extension, as
// defined in RFC 8285 section 4.
// It is a number between 1 and 255, and needs to have a consistent
// association with an URI for all RTP packets in an RTP session,
// such as that defined by a BUNDLE.
// We allow the value 0 to mean "not set".
class RtpHeaderExtensionId
    : public StrongAlias<class RtpHeaderExtensionIdTag, uint8_t> {
 public:
  static const RtpHeaderExtensionId kMinId;
  static const RtpHeaderExtensionId kMaxId;
  static const RtpHeaderExtensionId kOneByteHeaderExtensionMaxId;

  // Factory function for the NotSet value.
  static constexpr RtpHeaderExtensionId NotSet() {
    return RtpHeaderExtensionId(Internal{}, 0);
  }

  // The default constructor makes a NotSet.
  constexpr RtpHeaderExtensionId() : StrongAlias(0) {}
  // Implicit conversion from and to int, required for downstream
  // during conversion.
  // TODO: bugs.webrtc.org/514817938 - make explicit when downstream fixed.
  constexpr RtpHeaderExtensionId(int id)  // NOLINT: explicit
      : StrongAlias(id) {
    RTC_CHECK_GE(*this, kMinId);
    RTC_CHECK_LE(*this, kMaxId);
  }
  // TODO: bugs.webrtc.org/514817938 - RTC_DCHECK(id is valid).
  constexpr operator int() const& { return value(); }  // NOLINT: explicit

  // Since the range of uint8_t is 0..255, 0 is the only invalid value.
  // We use two names for the checks in order to indicate the intent of
  // the caller, in case the underlying type changes.
  constexpr bool Valid() const { return IsSet(); }
  constexpr bool IsSet() const { return value() != 0; }

  template <typename Sink>
  friend void AbslStringify(Sink& sink, RtpHeaderExtensionId id) {
    absl::Format(&sink, "%d", id.value());
  }

 private:
  class Internal {};
  explicit constexpr RtpHeaderExtensionId(Internal tag, int id)
      : StrongAlias(id) {}
};

inline constexpr RtpHeaderExtensionId RtpHeaderExtensionId::kMinId =
    RtpHeaderExtensionId(Internal{}, 1);
inline constexpr RtpHeaderExtensionId RtpHeaderExtensionId::kMaxId =
    RtpHeaderExtensionId(Internal{}, 255);
inline constexpr RtpHeaderExtensionId
    RtpHeaderExtensionId::kOneByteHeaderExtensionMaxId =
        RtpHeaderExtensionId(Internal{}, 14);

}  // namespace webrtc

#endif  // API_RTP_HEADER_EXTENSION_ID_H_
