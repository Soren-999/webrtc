/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>

#include "absl/cleanup/cleanup.h"
#include "modules/audio_coding/codecs/opus/opus_interface.h"
#include "rtc_base/byte_order.h"
#include "rtc_base/logging.h"
#include "test/gtest.h"

// This file tests the embedding of custom timestamps in Opus payloads using
// the extension formatting specified in draft-ietf-mlcodec-opus-extension-02.
//
// SDP Negotiation Summary:
// To use this extension (e.g., ID 32 for 'loopback-ts') in an application,
// support must be negotiated via SDP fmtp parameters:
// - 'extensions=32': Signals receiver support for extension ID 32.
// - 'sprop-extensions=32': Signals sender intent to use extension ID 32.
// - 'ext32-loopback-ts=1': Custom parameter specific to extension 32.
//
// Example SDP line:
// a=fmtp:111 extensions=32;ext32-loopback-ts=1
//
// Unknown or non-negotiated extensions must be ignored by the receiver.
namespace webrtc {
namespace {

// Constants for Opus packet framing and extension formatting according to
// draft-ietf-mlcodec-opus-extension-02.

// Opus TOC byte code masks.
// https://www.rfc-editor.org/rfc/rfc6716.html#section-3.1
constexpr uint8_t kOpusCodeMask = 0x03;
constexpr uint8_t kOpusCode0Bits = 0x00;
constexpr uint8_t kOpusCode3Bits = 0x03;

// Flags for the byte following TOC in Code 3 packets (signaling VBR, padding,
// and frame count).
constexpr uint8_t kOpusPaddingFlag = 0x40;

// Custom extension ID for timestamp.
// draft-ietf-mlcodec-opus-extension specifies IDs 3-31 for short extensions
// (length 0-1 bytes implied) and 32-127 for long extensions (explicit length).
constexpr int kTimestampExtensionId = 32;
constexpr size_t kTimestampSize = sizeof(int64_t);

// Helper to wrap a standard Opus packet (Code 0) into a Code 3 packet with
// padding containing a timestamp.
// From https://www.rfc-editor.org/rfc/rfc6716.html :
// * Code 0: One Frame in the Packet
// * Code 1: Two Frames in the Packet, Each with Equal Compressed Size
// * Code 2: Two Frames in the Packet, with Different Compressed Sizes
// * Code 3: A Signaled Number of Frames in the Packet
// This follows the extension formatting specified in
// draft-ietf-mlcodec-opus-extension.
bool WrapWithTimestampExtension(std::span<const uint8_t> src,
                                int64_t timestamp,
                                std::span<uint8_t> dst,
                                size_t& dst_len) {
  if (src.empty())
    return false;

  // Check if it's Code 0 (last 2 bits are 00)
  if ((src[0] & kOpusCodeMask) != kOpusCode0Bits) {
    // Not Code 0, not supported in this simple helper.
    return false;
  }

  // Extension format for ID >= 32 (Long Extension):
  // - ID byte: (ID << 1) | L
  // - Length bytes (optional): if L=1, length is explicitly encoded.
  // - Payload: extension data.
  // In this helper, we assume it is the ONLY and LAST extension, so we can set
  // L=0. When L=0, the length is implied by the remaining buffer size.

  size_t padding_len = 1 + kTimestampSize;  // 1 byte ID + 8 bytes timestamp
  size_t required_len =
      src.size() + 2 + padding_len;  // TOC + M + PadLen + Payload + Padding

  if (dst.size() < required_len)
    return false;

  // 1. TOC byte: change code to 3 (11)
  dst[0] = (src[0] & ~kOpusCodeMask) | kOpusCode3Bits;

  // 2. Frame count byte (M): 1 frame, padding flag set
  // Format: v | p | count
  // v = 0 (CBR or 1 frame implied), p = 1, count = 1.
  dst[1] = kOpusPaddingFlag | 0x01;

  // 3. Padding length byte
  dst[2] = static_cast<uint8_t>(padding_len);

  // 4. Copy original payload (excluding original TOC)
  std::copy(src.begin() + 1, src.end(), dst.begin() + 3);

  // 5. Add padding (extension)
  size_t padding_offset = 3 + src.size() - 1;

  // ID byte: (ID << 1) | L. We use L=0 because it's the last extension.
  dst[padding_offset] = (kTimestampExtensionId << 1) | 0;

  // Copy timestamp bytes safely in network byte order
  uint8_t timestamp_bytes[kTimestampSize];
  int64_t network_timestamp = HostToNetwork64(timestamp);
  memcpy(timestamp_bytes, &network_timestamp, kTimestampSize);
  std::span<const uint8_t, kTimestampSize> ts_span(timestamp_bytes);
  std::copy(ts_span.begin(), ts_span.end(), dst.begin() + padding_offset + 1);

  dst_len = required_len;
  return true;
}

// Helper to parse the timestamp extension from a Code 3 packet.
// This follows the extension formatting specified in
// draft-ietf-mlcodec-opus-extension.
bool ParseTimestampExtension(std::span<const uint8_t> src, int64_t& timestamp) {
  if (src.size() < 3)
    return false;

  // Check if it's Code 3
  if ((src[0] & kOpusCodeMask) != kOpusCode3Bits)
    return false;

  // Check padding flag in M byte
  if ((src[1] & kOpusPaddingFlag) == 0)
    return false;

  uint8_t padding_len = src[2];
  if (padding_len < 1 + kTimestampSize)
    return false;
  if (src.size() < padding_len)
    return false;

  size_t padding_offset = src.size() - padding_len;

  // Check ID byte. We expect (ID << 1) | 0 because it was written as last
  // extension.
  if (src[padding_offset] != ((kTimestampExtensionId << 1) | 0))
    return false;

  // Copy timestamp bytes
  uint8_t timestamp_bytes[kTimestampSize];
  std::copy(src.begin() + padding_offset + 1,
            src.begin() + padding_offset + 1 + kTimestampSize, timestamp_bytes);
  memcpy(&timestamp, timestamp_bytes, kTimestampSize);
  timestamp = NetworkToHost64(timestamp);

  return true;
}

}  // namespace

// This test verifies that a custom 64-bit timestamp can be embedded in an
// Opus packet using the extension formatting (in the padding area) and
// successfully extracted on the decoding side.
//
// It performs the following steps:
// 1. Encodes a silent audio frame to get a standard Opus packet (Code 0).
// 2. Wraps the packet into a Code 3 packet with padding containing the
//    timestamp.
// 3. Parses the modified packet to extract and verify the timestamp.
// 4. Decodes the modified packet to ensure that standard decoding still works
//    (backward compatibility), ignoring the padding.
TEST(OpusExtensionsTest, EncodeDecodeWithTimestamp) {
  WebRtcOpusEncInst* encoder;
  WebRtcOpusDecInst* decoder;

  ASSERT_EQ(0, WebRtcOpus_EncoderCreate(&encoder, 1, 0, 48000));
  absl::Cleanup cleanup_encoder = [&encoder] {
    WebRtcOpus_EncoderFree(encoder);
  };

  ASSERT_EQ(0, WebRtcOpus_DecoderCreate(&decoder, 1, 48000));
  absl::Cleanup cleanup_decoder = [&decoder] {
    WebRtcOpus_DecoderFree(decoder);
  };

  int16_t input_audio[960] = {0};  // 20ms at 48kHz
  uint8_t bitstream[2000];

  int encoded_bytes =
      WebRtcOpus_Encode(encoder, input_audio, 960, 2000, bitstream);
  ASSERT_GT(encoded_bytes, 0);

  uint8_t modified_bitstream[2000];
  size_t modified_len = 0;
  int64_t input_timestamp = 0x1234567890ABCDEFULL;

  std::span<const uint8_t> src_span(bitstream, encoded_bytes);
  std::span<uint8_t> dst_span(modified_bitstream, 2000);

  ASSERT_TRUE(WrapWithTimestampExtension(src_span, input_timestamp, dst_span,
                                         modified_len));

  int64_t output_timestamp = 0;
  std::span<const uint8_t> modified_span(modified_bitstream, modified_len);
  ASSERT_TRUE(ParseTimestampExtension(modified_span, output_timestamp));
  EXPECT_EQ(input_timestamp, output_timestamp);

  RTC_LOG(LS_INFO) << "Extracted timestamp: " << output_timestamp;

  int16_t output_audio[960];
  int16_t audio_type;
  int decoded_samples = WebRtcOpus_Decode(
      decoder, modified_bitstream, modified_len, output_audio, &audio_type);

  EXPECT_EQ(960, decoded_samples);
}

}  // namespace webrtc
