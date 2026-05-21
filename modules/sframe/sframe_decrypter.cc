/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/sframe/sframe_decrypter.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "api/make_ref_counted.h"
#include "api/rtc_error.h"
#include "api/scoped_refptr.h"
#include "api/sframe/sframe_types.h"
#include "third_party/sframe/src/include/sframe/sframe.h"

namespace webrtc {

namespace {
sframe::CipherSuite ToSframeCipherSuite(SframeCipherSuite suite) {
  switch (suite) {
    case SframeCipherSuite::kAes128CtrHmacSha256_80:
      return sframe::CipherSuite::AES_128_CTR_HMAC_SHA256_80;
    case SframeCipherSuite::kAes128CtrHmacSha256_64:
      return sframe::CipherSuite::AES_128_CTR_HMAC_SHA256_64;
    case SframeCipherSuite::kAes128CtrHmacSha256_32:
      return sframe::CipherSuite::AES_128_CTR_HMAC_SHA256_32;
    case SframeCipherSuite::kAes128GcmSha256_128:
      return sframe::CipherSuite::AES_GCM_128_SHA256;
    case SframeCipherSuite::kAes256GcmSha512_128:
      return sframe::CipherSuite::AES_GCM_256_SHA512;
  }
}
}  // namespace

class SframeDecrypter::Impl {
 public:
  explicit Impl(SframeCipherSuite cipher_suite)
      : context_(ToSframeCipherSuite(cipher_suite)) {}

  RTCError AddDecryptionKey(uint64_t key_id,
                            std::span<const uint8_t> key_material) {
    auto result = context_.add_key(
        key_id, sframe::KeyUsage::unprotect,
        sframe::input_bytes(key_material.data(), key_material.size()));
    if (result.is_err()) {
      return RTCError(RTCErrorType::INTERNAL_ERROR,
                      "Failed to add decryption key");
    }

    return RTCError::OK();
  }

  RTCError RemoveDecryptionKey(uint64_t key_id) {
    context_.remove_key(key_id);
    return RTCError::OK();
  }

  RTCErrorOr<size_t> Decrypt(std::span<const uint8_t> encrypted_frame,
                             std::span<const uint8_t> additional_data,
                             std::span<uint8_t> frame) {
    auto result = context_.unprotect(
        sframe::output_bytes(frame.data(), frame.size()),
        sframe::input_bytes(encrypted_frame.data(), encrypted_frame.size()),
        sframe::input_bytes(additional_data.data(), additional_data.size()));
    if (result.is_err()) {
      return RTCError(RTCErrorType::INTERNAL_ERROR, "Sframe decryption failed");
    }
    return result.value().size();
  }

  size_t GetMaxPlaintextByteSize(size_t encrypted_frame_size) {
    // Plaintext is always smaller than ciphertext (header + AEAD tag removed).
    return encrypted_frame_size;
  }

 private:
  sframe::Context context_;
};

scoped_refptr<SframeDecrypter> SframeDecrypter::Create(
    SframeCipherSuite cipher_suite) {
  return make_ref_counted<SframeDecrypter>(cipher_suite);
}

SframeDecrypter::SframeDecrypter(SframeCipherSuite cipher_suite)
    : impl_(std::make_unique<Impl>(cipher_suite)) {}

SframeDecrypter::~SframeDecrypter() = default;

RTCError SframeDecrypter::AddDecryptionKey(
    uint64_t key_id,
    std::span<const uint8_t> key_material) {
  return impl_->AddDecryptionKey(key_id, key_material);
}

RTCError SframeDecrypter::RemoveDecryptionKey(uint64_t key_id) {
  return impl_->RemoveDecryptionKey(key_id);
}

RTCErrorOr<size_t> SframeDecrypter::Decrypt(
    std::span<const uint8_t> encrypted_frame,
    std::span<const uint8_t> additional_data,
    std::span<uint8_t> frame) {
  return impl_->Decrypt(encrypted_frame, additional_data, frame);
}

size_t SframeDecrypter::GetMaxPlaintextByteSize(size_t encrypted_frame_size) {
  return impl_->GetMaxPlaintextByteSize(encrypted_frame_size);
}

}  // namespace webrtc
