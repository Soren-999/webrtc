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

#import <Foundation/Foundation.h>
#import <Security/Security.h>

#include <memory>
#include <vector>

#include "rtc_base/logging.h"
#include "rtc_base/ssl_certificate.h"
#include "sdk/objc/helpers/scoped_cftyperef.h"

namespace webrtc {

namespace {

class AppleSSLCertificateVerifier : public webrtc::SSLCertificateVerifier {
 public:
  ~AppleSSLCertificateVerifier() override = default;

  bool VerifyChain(const SSLCertChain& chain) override {
    if (chain.GetSize() == 0) {
      RTC_LOG(LS_ERROR) << "Empty certificate chain";
      return false;
    }

    RTC_LOG(LS_INFO) << "Verifying certificate chain using Apple Security "
                     << "Framework, chain length: " << chain.GetSize();

    std::vector<ScopedCFTypeRef<SecCertificateRef>> sec_certs;
    for (size_t i = 0; i < chain.GetSize(); ++i) {
      const SSLCertificate& cert = chain.Get(i);
      webrtc::Buffer der_buffer;
      cert.ToDER(&der_buffer);

      if (der_buffer.size() == 0) {
        RTC_LOG(LS_ERROR) << "Empty DER certificate data in chain";
        return false;
      }

      NSData* cert_data = [NSData dataWithBytes:der_buffer.data()
                                         length:der_buffer.size()];
      if (!cert_data) {
        RTC_LOG(LS_ERROR) << "Failed to create NSData from DER buffer";
        return false;
      }

      ScopedCFTypeRef<SecCertificateRef> sec_cert(
          SecCertificateCreateWithData(nullptr, (__bridge CFDataRef)cert_data));
      if (!sec_cert.get()) {
        RTC_LOG(LS_ERROR) << "Failed to create SecCertificate from DER data";
        return false;
      }

      ScopedCFTypeRef<CFStringRef> summary(
          SecCertificateCopySubjectSummary(sec_cert.get()));
      if (summary.get()) {
        NSString* summaryStr = (__bridge NSString*)summary.get();
        RTC_LOG(LS_INFO) << "  Chain[" << sec_certs.size()
                         << "]: " << [summaryStr UTF8String];
      }

      sec_certs.push_back(std::move(sec_cert));
    }

    std::vector<const void*> cert_ptrs;
    for (const auto& cert : sec_certs) {
      cert_ptrs.push_back(cert.get());
    }

    ScopedCFTypeRef<CFArrayRef> cert_array(CFArrayCreate(
        nullptr, cert_ptrs.data(), cert_ptrs.size(), &kCFTypeArrayCallBacks));
    if (!cert_array.get()) {
      RTC_LOG(LS_ERROR) << "Failed to create certificate array";
      return false;
    }

    ScopedCFTypeRef<SecPolicyRef> policy(SecPolicyCreateBasicX509());
    if (!policy.get()) {
      RTC_LOG(LS_ERROR) << "Failed to create X509 policy";
      return false;
    }

    SecTrustRef trust_ref = nullptr;
    OSStatus status = SecTrustCreateWithCertificates(
        cert_array.get(), policy.get(), &trust_ref);
    if (status != errSecSuccess || !trust_ref) {
      RTC_LOG(LS_ERROR) << "Failed to create trust object, status: " << status;
      return false;
    }
    ScopedCFTypeRef<SecTrustRef> trust(trust_ref);

    status = SecTrustSetAnchorCertificatesOnly(trust.get(), false);
    if (status != errSecSuccess) {
      RTC_LOG(LS_WARNING)
          << "Failed to configure trust to use system anchors, status: "
          << status;
    }

    CFErrorRef error = nullptr;
    bool is_trusted = SecTrustEvaluateWithError(trust.get(), &error);

    if (error) {
      ScopedCFTypeRef<CFErrorRef> scoped_error(error);
      NSError* ns_error = (__bridge NSError*)error;
      RTC_LOG(LS_WARNING) << "Certificate verification error: "
                          << [[ns_error localizedDescription] UTF8String];
    }

    RTC_LOG(LS_INFO) << "Certificate chain verification result: "
                     << (is_trusted ? "TRUSTED" : "NOT TRUSTED");

    return is_trusted;
  }
};

}  // namespace

std::unique_ptr<webrtc::SSLCertificateVerifier>
    CreateSystemSSLCertificateVerifier() {
  return std::make_unique<AppleSSLCertificateVerifier>();
}

}  // namespace webrtc
