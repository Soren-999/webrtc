/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_tools/ssl_tester/ssl_certificate_verifier_factory.h"

#if !defined(WEBRTC_LINUX) && !defined(WEBRTC_MAC)

namespace webrtc {

namespace {

class RejectEverythingCertificateVerifier : public SSLCertificateVerifier {
 public:
  RejectEverythingCertificateVerifier() = default;
  ~RejectEverythingCertificateVerifier() override = default;

  bool VerifyChain(const SSLCertChain& chain) override {
    RTC_LOG(LS_WARNING)
        << "No system certificate verifier available on this platform; "
           "rejecting all certificates";
    return false;
  }
};

}  // namespace

std::unique_ptr<SSLCertificateVerifier> CreateSystemSSLCertificateVerifier() {
  return std::make_unique<RejectEverythingCertificateVerifier>();
}

}  // namespace webrtc

#endif  // !defined(WEBRTC_LINUX) && !defined(WEBRTC_MAC)
