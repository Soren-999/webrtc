/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <cstdint>
#include <vector>

#include "modules/sframe/sframe_decrypter.h"
#include "modules/sframe/sframe_encrypter.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

constexpr uint64_t kKeyId = 7;
const std::vector<uint8_t> kKeyMaterial = {0x00, 0x01, 0x02, 0x03, 0x04, 0x05,
                                           0x06, 0x07, 0x08, 0x09, 0x0a, 0x0b,
                                           0x0c, 0x0d, 0x0e, 0x0f};
const std::vector<uint8_t> kPlaintext = {0xde, 0xad, 0xbe, 0xef, 0x01,
                                         0x02, 0x03, 0x04, 0x05, 0x06};

class SframeEncrypterDecrypterTest : public ::testing::Test {
 protected:
  SframeEncrypterDecrypterTest()
      : encrypter_(
            SframeEncrypter::Create(SframeCipherSuite::kAes128GcmSha256_128)),
        decrypter_(
            SframeDecrypter::Create(SframeCipherSuite::kAes128GcmSha256_128)) {}

  scoped_refptr<SframeEncrypter> encrypter_;
  scoped_refptr<SframeDecrypter> decrypter_;
};

TEST_F(SframeEncrypterDecrypterTest, SetEncryptionKeySucceeds) {
  EXPECT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());
}

TEST_F(SframeEncrypterDecrypterTest, AddDecryptionKeySucceeds) {
  EXPECT_TRUE(decrypter_->AddDecryptionKey(kKeyId, kKeyMaterial).ok());
}

TEST_F(SframeEncrypterDecrypterTest, RemoveDecryptionKeySucceeds) {
  EXPECT_TRUE(decrypter_->AddDecryptionKey(kKeyId, kKeyMaterial).ok());
  EXPECT_TRUE(decrypter_->RemoveDecryptionKey(kKeyId).ok());
}

TEST_F(SframeEncrypterDecrypterTest, EncryptProducesCiphertext) {
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());

  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());
  std::vector<uint8_t> ciphertext(max_ct_size);

  auto result = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                    std::span<uint8_t>(ciphertext));
  ASSERT_TRUE(result.ok());
  EXPECT_GT(result.value(), kPlaintext.size());
}

TEST_F(SframeEncrypterDecrypterTest, EncryptThenDecryptRoundTrip) {
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());
  ASSERT_TRUE(decrypter_->AddDecryptionKey(kKeyId, kKeyMaterial).ok());

  // Encrypt.
  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());
  std::vector<uint8_t> ciphertext(max_ct_size);
  auto enc_result = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                        std::span<uint8_t>(ciphertext));
  ASSERT_TRUE(enc_result.ok());
  size_t ct_size = enc_result.value();
  ciphertext.resize(ct_size);

  // Decrypt.
  size_t max_pt_size = decrypter_->GetMaxPlaintextByteSize(ct_size);
  std::vector<uint8_t> plaintext(max_pt_size);
  auto dec_result = decrypter_->Decrypt(ciphertext, /*additional_data=*/{},
                                        std::span<uint8_t>(plaintext));
  ASSERT_TRUE(dec_result.ok());
  plaintext.resize(dec_result.value());

  EXPECT_EQ(plaintext, kPlaintext);
}

TEST_F(SframeEncrypterDecrypterTest, EncryptThenDecryptWithAdditionalData) {
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());
  ASSERT_TRUE(decrypter_->AddDecryptionKey(kKeyId, kKeyMaterial).ok());

  const std::vector<uint8_t> aad = {0xaa, 0xbb, 0xcc};

  // Encrypt with AAD.
  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());
  std::vector<uint8_t> ciphertext(max_ct_size);
  auto enc_result =
      encrypter_->Encrypt(kPlaintext, aad, std::span<uint8_t>(ciphertext));
  ASSERT_TRUE(enc_result.ok());
  size_t ct_size = enc_result.value();
  ciphertext.resize(ct_size);

  // Decrypt with same AAD.
  std::vector<uint8_t> plaintext(decrypter_->GetMaxPlaintextByteSize(ct_size));
  auto dec_result =
      decrypter_->Decrypt(ciphertext, aad, std::span<uint8_t>(plaintext));
  ASSERT_TRUE(dec_result.ok());
  plaintext.resize(dec_result.value());

  EXPECT_EQ(plaintext, kPlaintext);
}

TEST_F(SframeEncrypterDecrypterTest, DecryptFailsWithWrongKey) {
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());

  const std::vector<uint8_t> wrong_key = {0xff, 0xfe, 0xfd, 0xfc, 0xfb, 0xfa,
                                          0xf9, 0xf8, 0xf7, 0xf6, 0xf5, 0xf4,
                                          0xf3, 0xf2, 0xf1, 0xf0};
  ASSERT_TRUE(decrypter_->AddDecryptionKey(kKeyId, wrong_key).ok());

  // Encrypt.
  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());
  std::vector<uint8_t> ciphertext(max_ct_size);
  auto enc_result = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                        std::span<uint8_t>(ciphertext));
  ASSERT_TRUE(enc_result.ok());
  size_t ct_size = enc_result.value();
  ciphertext.resize(ct_size);

  // Decrypt with wrong key should fail.
  std::vector<uint8_t> plaintext(decrypter_->GetMaxPlaintextByteSize(ct_size));
  auto dec_result = decrypter_->Decrypt(ciphertext, /*additional_data=*/{},
                                        std::span<uint8_t>(plaintext));
  EXPECT_FALSE(dec_result.ok());
}

TEST_F(SframeEncrypterDecrypterTest, DecryptFailsAfterKeyRemoved) {
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());
  ASSERT_TRUE(decrypter_->AddDecryptionKey(kKeyId, kKeyMaterial).ok());

  // Encrypt.
  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());
  std::vector<uint8_t> ciphertext(max_ct_size);
  auto enc_result = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                        std::span<uint8_t>(ciphertext));
  ASSERT_TRUE(enc_result.ok());
  size_t ct_size = enc_result.value();
  ciphertext.resize(ct_size);

  // Remove the key, then try to decrypt.
  ASSERT_TRUE(decrypter_->RemoveDecryptionKey(kKeyId).ok());
  std::vector<uint8_t> plaintext(decrypter_->GetMaxPlaintextByteSize(ct_size));
  auto dec_result = decrypter_->Decrypt(ciphertext, /*additional_data=*/{},
                                        std::span<uint8_t>(plaintext));
  EXPECT_FALSE(dec_result.ok());
}

TEST_F(SframeEncrypterDecrypterTest, DecryptFailsWithWrongAdditionalData) {
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());
  ASSERT_TRUE(decrypter_->AddDecryptionKey(kKeyId, kKeyMaterial).ok());

  const std::vector<uint8_t> aad = {0xaa, 0xbb, 0xcc};
  const std::vector<uint8_t> wrong_aad = {0x11, 0x22, 0x33};

  // Encrypt with AAD.
  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());
  std::vector<uint8_t> ciphertext(max_ct_size);
  auto enc_result =
      encrypter_->Encrypt(kPlaintext, aad, std::span<uint8_t>(ciphertext));
  ASSERT_TRUE(enc_result.ok());
  size_t ct_size = enc_result.value();
  ciphertext.resize(ct_size);

  // Decrypt with different AAD should fail.
  std::vector<uint8_t> plaintext(decrypter_->GetMaxPlaintextByteSize(ct_size));
  auto dec_result =
      decrypter_->Decrypt(ciphertext, wrong_aad, std::span<uint8_t>(plaintext));
  EXPECT_FALSE(dec_result.ok());
}

TEST_F(SframeEncrypterDecrypterTest, EncryptFailsWithoutKey) {
  // No key set — encryption should fail.
  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());
  std::vector<uint8_t> ciphertext(max_ct_size);
  auto result = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                    std::span<uint8_t>(ciphertext));
  EXPECT_FALSE(result.ok());
}

TEST_F(SframeEncrypterDecrypterTest, DecryptFailsWithTruncatedCiphertext) {
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());
  ASSERT_TRUE(decrypter_->AddDecryptionKey(kKeyId, kKeyMaterial).ok());

  // Encrypt.
  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());
  std::vector<uint8_t> ciphertext(max_ct_size);
  auto enc_result = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                        std::span<uint8_t>(ciphertext));
  ASSERT_TRUE(enc_result.ok());
  size_t ct_size = enc_result.value();
  ciphertext.resize(ct_size);

  // Truncate the ciphertext.
  std::vector<uint8_t> truncated(ciphertext.begin(),
                                 ciphertext.begin() + ct_size / 2);
  std::vector<uint8_t> plaintext(
      decrypter_->GetMaxPlaintextByteSize(truncated.size()));
  auto dec_result = decrypter_->Decrypt(truncated, /*additional_data=*/{},
                                        std::span<uint8_t>(plaintext));
  EXPECT_FALSE(dec_result.ok());
}

TEST_F(SframeEncrypterDecrypterTest,
       MultipleEncryptionsProduceDifferentOutput) {
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());

  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());

  std::vector<uint8_t> ct1(max_ct_size);
  auto r1 = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                std::span<uint8_t>(ct1));
  ASSERT_TRUE(r1.ok());
  ct1.resize(r1.value());

  std::vector<uint8_t> ct2(max_ct_size);
  auto r2 = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                std::span<uint8_t>(ct2));
  ASSERT_TRUE(r2.ok());
  ct2.resize(r2.value());

  // SFrame uses a counter, so successive encryptions of the same plaintext
  // should produce different ciphertexts.
  EXPECT_NE(ct1, ct2);
}

TEST_F(SframeEncrypterDecrypterTest, MultipleKeyRotation) {
  constexpr uint64_t kKeyId2 = 42;
  const std::vector<uint8_t> key2 = {0x10, 0x11, 0x12, 0x13, 0x14, 0x15,
                                     0x16, 0x17, 0x18, 0x19, 0x1a, 0x1b,
                                     0x1c, 0x1d, 0x1e, 0x1f};

  // Set up first key and encrypt.
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId, kKeyMaterial).ok());
  ASSERT_TRUE(decrypter_->AddDecryptionKey(kKeyId, kKeyMaterial).ok());

  size_t max_ct_size = encrypter_->GetMaxCiphertextByteSize(kPlaintext.size());
  std::vector<uint8_t> ct1(max_ct_size);
  auto r1 = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                std::span<uint8_t>(ct1));
  ASSERT_TRUE(r1.ok());
  ct1.resize(r1.value());

  // Rotate to second key and encrypt.
  ASSERT_TRUE(encrypter_->SetEncryptionKey(kKeyId2, key2).ok());
  ASSERT_TRUE(decrypter_->AddDecryptionKey(kKeyId2, key2).ok());

  std::vector<uint8_t> ct2(max_ct_size);
  auto r2 = encrypter_->Encrypt(kPlaintext, /*additional_data=*/{},
                                std::span<uint8_t>(ct2));
  ASSERT_TRUE(r2.ok());
  ct2.resize(r2.value());

  // Decrypt both — decrypter holds both keys.
  std::vector<uint8_t> pt1(decrypter_->GetMaxPlaintextByteSize(ct1.size()));
  auto d1 =
      decrypter_->Decrypt(ct1, /*additional_data=*/{}, std::span<uint8_t>(pt1));
  ASSERT_TRUE(d1.ok());
  pt1.resize(d1.value());
  EXPECT_EQ(pt1, kPlaintext);

  std::vector<uint8_t> pt2(decrypter_->GetMaxPlaintextByteSize(ct2.size()));
  auto d2 =
      decrypter_->Decrypt(ct2, /*additional_data=*/{}, std::span<uint8_t>(pt2));
  ASSERT_TRUE(d2.ok());
  pt2.resize(d2.value());
  EXPECT_EQ(pt2, kPlaintext);
}

TEST_F(SframeEncrypterDecrypterTest, GetMaxCiphertextByteSizeIsLarger) {
  EXPECT_GT(encrypter_->GetMaxCiphertextByteSize(100), 100u);
}

TEST_F(SframeEncrypterDecrypterTest, GetMaxPlaintextByteSizeIsAtLeastInput) {
  EXPECT_GE(decrypter_->GetMaxPlaintextByteSize(100), 100u);
}

}  // namespace
}  // namespace webrtc
