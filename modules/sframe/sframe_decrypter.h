/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_SFRAME_SFRAME_DECRYPTER_H_
#define MODULES_SFRAME_SFRAME_DECRYPTER_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "api/rtc_error.h"
#include "api/scoped_refptr.h"
#include "api/sframe/sframe_types.h"
#include "modules/sframe/sframe_media_decrypter_interface.h"

namespace sframe {
class Context;
}  // namespace sframe

namespace webrtc {

class SframeDecrypter : public SframeMediaDecrypterInterface {
 public:
  static scoped_refptr<SframeDecrypter> Create(SframeCipherSuite cipher_suite);

  explicit SframeDecrypter(SframeCipherSuite cipher_suite);
  ~SframeDecrypter() override;

  // SframeDecrypterInterface implementation.
  RTCError AddDecryptionKey(uint64_t key_id,
                            std::span<const uint8_t> key_material) override;
  RTCError RemoveDecryptionKey(uint64_t key_id) override;

  // SframeMediaDecrypterInterface implementation.
  RTCErrorOr<size_t> Decrypt(std::span<const uint8_t> encrypted_frame,
                             std::span<const uint8_t> additional_data,
                             std::span<uint8_t> frame) override;

  size_t GetMaxPlaintextByteSize(size_t encrypted_frame_size) override;

 private:
  std::unique_ptr<sframe::Context> context_;
};

}  // namespace webrtc

#endif  // MODULES_SFRAME_SFRAME_DECRYPTER_H_
