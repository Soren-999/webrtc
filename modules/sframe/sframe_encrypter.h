/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_SFRAME_SFRAME_ENCRYPTER_H_
#define MODULES_SFRAME_SFRAME_ENCRYPTER_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "api/rtc_error.h"
#include "api/scoped_refptr.h"
#include "api/sframe/sframe_types.h"
#include "modules/sframe/sframe_media_encrypter_interface.h"

namespace sframe {
class Context;
}  // namespace sframe

namespace webrtc {

class SframeEncrypter : public SframeMediaEncrypterInterface {
 public:
  static scoped_refptr<SframeEncrypter> Create(SframeCipherSuite cipher_suite);

  explicit SframeEncrypter(SframeCipherSuite cipher_suite);
  ~SframeEncrypter() override;

  // SframeEncrypterInterface implementation.
  RTCError SetEncryptionKey(uint64_t key_id,
                            std::span<const uint8_t> key_material) override;

  // SframeMediaEncrypterInterface implementation.
  RTCErrorOr<size_t> Encrypt(std::span<const uint8_t> frame,
                             std::span<const uint8_t> additional_data,
                             std::span<uint8_t> encrypted_frame) override;

  size_t GetMaxCiphertextByteSize(size_t frame_size) override;

 private:
  std::unique_ptr<sframe::Context> context_;
  uint64_t active_key_id_ = 0;
};

}  // namespace webrtc

#endif  // MODULES_SFRAME_SFRAME_ENCRYPTER_H_
