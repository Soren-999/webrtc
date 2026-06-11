/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_SFRAME_SFRAME_DECRYPTOR_H_
#define MODULES_SFRAME_SFRAME_DECRYPTOR_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "api/rtc_error.h"
#include "api/scoped_refptr.h"
#include "api/sequence_checker.h"
#include "api/sframe/sframe_types.h"
#include "modules/sframe/sframe_media_decryptor_interface.h"
#include "rtc_base/system/no_unique_address.h"
#include "rtc_base/thread_annotations.h"

namespace sframe {
class Context;
}  // namespace sframe

namespace webrtc {

class SframeDecryptor : public SframeMediaDecryptorInterface {
 public:
  static scoped_refptr<SframeDecryptor> Create(SframeCipherSuite cipher_suite);

  explicit SframeDecryptor(SframeCipherSuite cipher_suite);
  ~SframeDecryptor() override;

  // SframeDecryptorInterface implementation.
  RTCError AddDecryptionKey(uint64_t key_id,
                            std::span<const uint8_t> key_material) override;
  RTCError RemoveDecryptionKey(uint64_t key_id) override;

  // SframeMediaDecryptorInterface implementation.
  RTCErrorOr<size_t> Decrypt(std::span<const uint8_t> encrypted_frame,
                             std::span<const uint8_t> additional_data,
                             std::span<uint8_t> frame) override;

  size_t GetMaxPlaintextByteSize(size_t encrypted_frame_size) override;

 private:
  // Conceptually represents the receive-side packet-delivery sequence.
  // TODO(bugs.webrtc.org/42222117): Today this binds to the worker thread
  // because the packet-delivery hop in Call has not yet been moved to the
  // network thread. Once that migration completes this checker will bind to
  // the network thread without changing this class.
  RTC_NO_UNIQUE_ADDRESS SequenceChecker sequence_checker_;

  std::unique_ptr<sframe::Context> context_ RTC_GUARDED_BY(sequence_checker_);
};

}  // namespace webrtc

#endif  // MODULES_SFRAME_SFRAME_DECRYPTOR_H_
