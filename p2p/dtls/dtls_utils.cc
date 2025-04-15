/*
 *  Copyright 2024 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "p2p/dtls/dtls_utils.h"

#include <cstdint>
#include <optional>

#include "api/array_view.h"
#include "rtc_base/byte_buffer.h"

namespace {
// https://datatracker.ietf.org/doc/html/rfc5246#appendix-A.1
const uint8_t kDtlsChangeCipherSpecRecord = 20;
const uint8_t kDtlsHandshakeRecord = 22;

// https://www.rfc-editor.org/rfc/rfc9147.html#section-4
const uint8_t kFixedBitmask = 0b00100000;
}  // namespace

namespace webrtc {

bool IsDtlsPacket(rtc::ArrayView<const uint8_t> payload) {
  const uint8_t* u = payload.data();
  return (payload.size() >= kDtlsRecordHeaderLen && (u[0] > 19 && u[0] < 64));
}

bool IsDtlsClientHelloPacket(rtc::ArrayView<const uint8_t> payload) {
  if (!IsDtlsPacket(payload)) {
    return false;
  }
  const uint8_t* u = payload.data();
  return payload.size() > 17 && u[0] == kDtlsHandshakeRecord && u[13] == 1;
}

bool IsDtlsHandshakePacket(rtc::ArrayView<const uint8_t> payload) {
  if (!IsDtlsPacket(payload)) {
    return false;
  }
  // change cipher spec is not a handshake packet. This used
  // to work because it was aggregated with the session ticket
  // which is no more. It is followed by the encrypted handshake
  // message which starts with a handshake record (22) again.
  return payload.size() > 17 && (payload[0] == kDtlsHandshakeRecord ||
                                 payload[0] == kDtlsChangeCipherSpecRecord);
}

std::optional<uint32_t> GetDtlsEpochAndSequenceNumber(
    rtc::ArrayView<const uint8_t> dtls_packet) {
  ByteBufferReader record_buf(dtls_packet);
  // https://datatracker.ietf.org/doc/html/rfc6347#section-4.1
  uint8_t content_type;
  uint64_t epoch_and_seq;
  // Read content_type(1).
  if (!record_buf.ReadUInt8(&content_type)) {
    return std::nullopt;
  }

  // DTLS 1.3 rules:
  // https://www.rfc-editor.org/rfc/rfc9147.html#section-4.1
  if ((content_type & kFixedBitmask) == kFixedBitmask) {
    // Interpret as DTLSCipherText. We can not read it.
    return std::nullopt;
  }
  // Skip version(2), read epoch+seq(2+6).
  if (!(record_buf.Consume(2) && record_buf.ReadUInt64(&epoch_and_seq))) {
    return std::nullopt;
  }
  return epoch_and_seq;
}

uint32_t ComputeDtlsPacketHash(rtc::ArrayView<const uint8_t> dtls_packet) {
  std::optional<uint32_t> epoch_and_seq =
      GetDtlsEpochAndSequenceNumber(dtls_packet);
  return epoch_and_seq.value_or(0xffffffff);
}

}  // namespace webrtc
