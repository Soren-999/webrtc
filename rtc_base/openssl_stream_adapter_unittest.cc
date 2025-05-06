/*
 *  Copyright 2025 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_base/openssl_stream_adapter.h"

#include <openssl/ssl.h>

#include <set>

#include "test/gtest.h"
#include "test/scoped_key_value_config.h"

TEST(OpenSSLStreamAdapterTest, GetSupportedEphemeralKeyExchangeCipherGroups) {
  std::set<int> expected = {
#ifdef SSL_GROUP_SECP224R1
      SSL_GROUP_SECP224R1,
#endif
#ifdef SSL_GROUP_SECP256R1
      SSL_GROUP_SECP256R1,
#endif
#ifdef SSL_GROUP_SECP384R1
      SSL_GROUP_SECP384R1,
#endif
#ifdef SSL_GROUP_SECP521R1
      SSL_GROUP_SECP521R1,
#endif
#ifdef SSL_GROUP_X25519
      SSL_GROUP_X25519,
#endif
#ifdef SSL_GROUP_X25519_KYBER768_DRAFT00
      SSL_GROUP_X25519_KYBER768_DRAFT00,
#endif
#ifdef SSL_GROUP_X25519_MLKEM768
      SSL_GROUP_X25519_MLKEM768,
#endif
  };
  EXPECT_EQ(webrtc::OpenSSLStreamAdapter::
                GetSupportedEphemeralKeyExchangeCipherGroups(),
            expected);
}

TEST(OpenSSLStreamAdapterTest, GetEphemeralKeyExchangeCipherGroupName) {
#ifdef SSL_GROUP_SECP224R1
  EXPECT_EQ(
      *webrtc::OpenSSLStreamAdapter::GetEphemeralKeyExchangeCipherGroupName(
          SSL_GROUP_SECP224R1),
      "P-224");
#endif
#ifdef SSL_GROUP_SECP256R1
  EXPECT_EQ(
      *webrtc::OpenSSLStreamAdapter::GetEphemeralKeyExchangeCipherGroupName(
          SSL_GROUP_SECP256R1),
      "P-256");
#endif
#ifdef SSL_GROUP_SECP384R1
  EXPECT_EQ(
      *webrtc::OpenSSLStreamAdapter::GetEphemeralKeyExchangeCipherGroupName(
          SSL_GROUP_SECP384R1),
      "P-384");
#endif
#ifdef SSL_GROUP_SECP521R1
  EXPECT_EQ(
      *webrtc::OpenSSLStreamAdapter::GetEphemeralKeyExchangeCipherGroupName(
          SSL_GROUP_SECP521R1),
      "P-521");
#endif
#ifdef SSL_GROUP_X25519
  EXPECT_EQ(
      *webrtc::OpenSSLStreamAdapter::GetEphemeralKeyExchangeCipherGroupName(
          SSL_GROUP_X25519),
      "X25519");
#endif
#ifdef SSL_GROUP_X25519_KYBER768_DRAFT00
  EXPECT_EQ(
      *webrtc::OpenSSLStreamAdapter::GetEphemeralKeyExchangeCipherGroupName(
          SSL_GROUP_X25519_KYBER768_DRAFT00),
      "X25519Kyber768Draft00");
#endif
#ifdef SSL_GROUP_X25519_MLKEM768
  EXPECT_EQ(
      *webrtc::OpenSSLStreamAdapter::GetEphemeralKeyExchangeCipherGroupName(
          SSL_GROUP_X25519_MLKEM768),
      "X25519MLKEM768");
#endif

  EXPECT_FALSE(
      webrtc::OpenSSLStreamAdapter::GetEphemeralKeyExchangeCipherGroupName(0)
          .has_value());
}

TEST(OpenSSLStreamAdapterTest, GetDefaultEphemeralKeyExchangeCipherGroups) {
  std::vector<int> expected = {
#ifdef SSL_GROUP_X25519
      SSL_GROUP_X25519,
#endif
#ifdef SSL_GROUP_SECP256R1
      SSL_GROUP_SECP256R1,
#endif
#ifdef SSL_GROUP_SECP384R1
      SSL_GROUP_SECP384R1,
#endif
  };
  EXPECT_EQ(
      webrtc::OpenSSLStreamAdapter::GetDefaultEphemeralKeyExchangeCipherGroups(
          /* field_trials= */ nullptr),
      expected);
}

TEST(OpenSSLStreamAdapterTest,
     GetDefaultEphemeralKeyExchangeCipherGroupsWithPQC) {
  std::vector<int> expected = {
#ifdef SSL_GROUP_X25519_MLKEM768
      SSL_GROUP_X25519_MLKEM768,
#endif
#ifdef SSL_GROUP_X25519
      SSL_GROUP_X25519,
#endif
#ifdef SSL_GROUP_SECP256R1
      SSL_GROUP_SECP256R1,
#endif
#ifdef SSL_GROUP_SECP384R1
      SSL_GROUP_SECP384R1,
#endif
  };
  webrtc::test::ScopedKeyValueConfig field_trials(
      "WebRTC-EnableDtlsPqc/Enabled/");
  EXPECT_EQ(
      webrtc::OpenSSLStreamAdapter::GetDefaultEphemeralKeyExchangeCipherGroups(
          &field_trials),
      expected);
}
