/*
 *  Copyright 2018 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#import "RTCCertificate.h"

#import "base/RTCLogging.h"

#include "rtc_base/logging.h"
#include "rtc_base/rtc_certificate_generator.h"
#include "rtc_base/ssl_certificate.h"
#include "rtc_base/ssl_fingerprint.h"
#include "rtc_base/ssl_identity.h"

namespace {

// The RFC 4572 fingerprint is not part of the PEM representation, so it is
// derived from the certificate's SSLCertificate via ComputeDigest (wrapped by
// SSLFingerprint) using the same digest algorithm as the certificate signature.
NSString *RTCFingerprintForCertificate(
    const webrtc::RTCCertificate &certificate) {
  const webrtc::SSLCertificate &ssl_certificate =
      certificate.GetSSLCertificate();
  std::string algorithm;
  if (!ssl_certificate.GetSignatureDigestAlgorithm(&algorithm)) {
    return nil;
  }
  std::unique_ptr<webrtc::SSLFingerprint> fingerprint =
      webrtc::SSLFingerprint::Create(algorithm, ssl_certificate);
  return fingerprint ? @(fingerprint->ToString().c_str()) : nil;
}

}  // namespace

@implementation RTC_OBJC_TYPE (RTCCertificate)

@synthesize private_key = _private_key;
@synthesize certificate = _certificate;
@synthesize fingerprint = _fingerprint;

- (id)copyWithZone:(NSZone *)zone {
  id copy = [[[self class] alloc]
      initWithPrivateKey:[self.private_key copyWithZone:zone]
             certificate:[self.certificate copyWithZone:zone]
             fingerprint:[self.fingerprint copyWithZone:zone]];
  return copy;
}

- (instancetype)initWithPrivateKey:(NSString *)private_key
                       certificate:(NSString *)certificate {
  return [self initWithPrivateKey:private_key
                      certificate:certificate
                      fingerprint:nil];
}

- (instancetype)initWithPrivateKey:(NSString *)private_key
                       certificate:(NSString *)certificate
                       fingerprint:(nullable NSString *)fingerprint {
  self = [super init];
  if (self) {
    _private_key = [private_key copy];
    _certificate = [certificate copy];
    _fingerprint = [fingerprint copy];
  }
  return self;
}

+ (nullable RTC_OBJC_TYPE(RTCCertificate) *)generateCertificateWithParams:
    (NSDictionary *)params {
  webrtc::KeyType keyType = webrtc::KT_ECDSA;
  NSString *keyTypeString = [params valueForKey:@"name"];
  if (keyTypeString && [keyTypeString isEqualToString:@"RSASSA-PKCS1-v1_5"]) {
    keyType = webrtc::KT_RSA;
  }

  NSNumber *expires = [params valueForKey:@"expires"];
  webrtc::scoped_refptr<webrtc::RTCCertificate> cc_certificate = nullptr;
  if (expires != nil) {
    uint64_t expirationTimestamp = [expires unsignedLongLongValue];
    cc_certificate = webrtc::RTCCertificateGenerator::GenerateCertificate(
        webrtc::KeyParams(keyType), expirationTimestamp);
  } else {
    cc_certificate = webrtc::RTCCertificateGenerator::GenerateCertificate(
        webrtc::KeyParams(keyType), std::nullopt);
  }
  if (!cc_certificate) {
    RTCLogError(@"Failed to generate certificate.");
    return nullptr;
  }
  // grab PEMs and create an NS RTCCerticicate
  webrtc::RTCCertificatePEM pem = cc_certificate->ToPEM();
  std::string pem_private_key = pem.private_key();
  std::string pem_certificate = pem.certificate();
  RTC_LOG(LS_INFO) << "CERT PEM ";
  RTC_LOG(LS_INFO) << pem_certificate;

  RTC_OBJC_TYPE(RTCCertificate) *cert = [[RTC_OBJC_TYPE(RTCCertificate) alloc]
      initWithPrivateKey:@(pem_private_key.c_str())
             certificate:@(pem_certificate.c_str())
             fingerprint:RTCFingerprintForCertificate(*cc_certificate)];
  return cert;
}

@end
