/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef NET_DCSCTP_PACKET_PARAMETER_PORT_ELISION_ACCEPTABLE_PARAMETER_H_
#define NET_DCSCTP_PACKET_PARAMETER_PORT_ELISION_ACCEPTABLE_PARAMETER_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "net/dcsctp/packet/parameter/parameter.h"
#include "net/dcsctp/packet/tlv_trait.h"

namespace dcsctp {

// Experimental parameter: signals that the sender is willing to receive SCTP
// packets without the source/destination port fields in the common header
// (4 bytes saved per packet). When both peers advertise this parameter in
// INIT/INIT-ACK, post-handshake data packets carry only verification tag and
// checksum in the header; the receiver reconstructs the ports from its local
// configuration. Negotiation mirrors RFC 9653 zero-checksum.
//
// Parameter type is from the "skip if unrecognized, no error report"
// range (0x8000-0xBFFF). 0x8009 is an experimental assignment pending an
// IETF draft.
struct PortElisionAcceptableParameterConfig : ParameterConfig {
  static constexpr int kType = 0x8009;
  static constexpr size_t kHeaderSize = 4;
  static constexpr size_t kVariableLengthAlignment = 0;
};

class PortElisionAcceptableParameter
    : public Parameter,
      public TLVTrait<PortElisionAcceptableParameterConfig> {
 public:
  static constexpr int kType = PortElisionAcceptableParameterConfig::kType;

  PortElisionAcceptableParameter() = default;

  static std::optional<PortElisionAcceptableParameter> Parse(
      std::span<const uint8_t> data);

  void SerializeTo(std::vector<uint8_t>& out) const override;
  std::string ToString() const override;
};

}  // namespace dcsctp

#endif  // NET_DCSCTP_PACKET_PARAMETER_PORT_ELISION_ACCEPTABLE_PARAMETER_H_
