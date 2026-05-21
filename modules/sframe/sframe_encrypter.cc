/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/sframe/sframe_encrypter.h"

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

class SframeEncrypter::Impl {
 public:
  explicit Impl(SframeCipherSuite cipher_suite)
      : context_(ToSframeCipherSuite(cipher_suite)) {}

  RTCError SetEncryptionKey(uint64_t key_id,
                            std::span<const uint8_t> key_material) {
    auto result = context_.add_key(
        key_id, sframe::KeyUsage::protect,
        sframe::input_bytes(key_material.data(), key_material.size()));
    if (result.is_err()) {
      return RTCError(RTCErrorType::INTERNAL_ERROR,
                      "Failed to set encryption key");
    }

    if (active_key_id_ != 0 && active_key_id_ != key_id) {
      context_.remove_key(active_key_id_);
    }

    active_key_id_ = key_id;

    return RTCError::OK();
  }

  RTCErrorOr<size_t> Encrypt(std::span<const uint8_t> frame,
                             std::span<const uint8_t> additional_data,
                             std::span<uint8_t> encrypted_frame) {
    auto result = context_.protect(
        active_key_id_,
        sframe::output_bytes(encrypted_frame.data(), encrypted_frame.size()),
        sframe::input_bytes(frame.data(), frame.size()),
        sframe::input_bytes(additional_data.data(), additional_data.size()));
    if (result.is_err()) {
      return RTCError(RTCErrorType::INTERNAL_ERROR, "Sframe encryption failed");
    }
    return result.value().size();
  }

  size_t GetMaxCiphertextByteSize(size_t frame_size) {
    return frame_size + sframe::Context::max_overhead;
  }

 private:
  sframe::Context context_;
  uint64_t active_key_id_ = 0;
};

scoped_refptr<SframeEncrypter> SframeEncrypter::Create(
    SframeCipherSuite cipher_suite) {
  return make_ref_counted<SframeEncrypter>(cipher_suite);
}

SframeEncrypter::SframeEncrypter(SframeCipherSuite cipher_suite)
    : impl_(std::make_unique<Impl>(cipher_suite)) {}

SframeEncrypter::~SframeEncrypter() = default;

RTCError SframeEncrypter::SetEncryptionKey(
    uint64_t key_id,
    std::span<const uint8_t> key_material) {
  return impl_->SetEncryptionKey(key_id, key_material);
}

RTCErrorOr<size_t> SframeEncrypter::Encrypt(
    std::span<const uint8_t> frame,
    std::span<const uint8_t> additional_data,
    std::span<uint8_t> encrypted_frame) {
  return impl_->Encrypt(frame, additional_data, encrypted_frame);
}

size_t SframeEncrypter::GetMaxCiphertextByteSize(size_t frame_size) {
  return impl_->GetMaxCiphertextByteSize(frame_size);
}

}  // namespace webrtc
