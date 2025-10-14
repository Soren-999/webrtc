/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef RTC_TOOLS_SSL_TESTER_SSL_CERTIFICATE_VERIFIER_FACTORY_H_
#define RTC_TOOLS_SSL_TESTER_SSL_CERTIFICATE_VERIFIER_FACTORY_H_

#include <memory>

#include "rtc_base/ssl_certificate.h"

namespace webrtc {
std::unique_ptr<SSLCertificateVerifier> CreateSystemSSLCertificateVerifier();
}

#endif  // RTC_TOOLS_SSL_TESTER_SSL_CERTIFICATE_VERIFIER_FACTORY_H_
