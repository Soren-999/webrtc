/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <jni.h>

#include <memory>
#include <string>
#include <vector>

#include "absl/cleanup/cleanup.h"
#include "rtc_base/logging.h"
#include "rtc_base/ssl_certificate.h"
#include "rtc_tools/ssl_tester/ssl_certificate_verifier_factory.h"
#include "rtc_tools/ssl_tester/ssl_tester_jni/ByteArrayInputStream_jni.h"
#include "rtc_tools/ssl_tester/ssl_tester_jni/CertificateFactory_jni.h"
#include "rtc_tools/ssl_tester/ssl_tester_jni/TrustManagerFactory_jni.h"
#include "rtc_tools/ssl_tester/ssl_tester_jni/X509Certificate_jni.h"
#include "rtc_tools/ssl_tester/ssl_tester_jni/X509TrustManager_jni.h"
#include "sdk/android/native_api/jni/java_types.h"
#include "sdk/android/native_api/jni/jvm.h"
#include "third_party/jni_zero/jni_zero.h"

namespace webrtc {
namespace {

// Utility to log and clear Java exception (if any) after a JNI wrapper call.
bool CheckAndLogJavaException(JNIEnv* env, const char* context) {
  if (!env->ExceptionCheck()) {
    return false;
  }
  RTC_LOG(LS_ERROR) << "Java exception during: " << context;
  env->ExceptionDescribe();
  env->ExceptionClear();
  return true;
}

class AndroidSSLCertificateVerifier : public SSLCertificateVerifier {
 public:
  ~AndroidSSLCertificateVerifier() override = default;

  bool VerifyChain(const SSLCertChain& chain) override {
    if (chain.GetSize() == 0) {
      RTC_LOG(LS_ERROR) << "Empty certificate chain";
      return false;
    }

    // Requires a running JVM; will fail if not invoked from a zygote process.
    RTC_LOG(LS_INFO)
        << "Attempting to attach to JVM for certificate verification";

    JNIEnv* env = AttachCurrentThreadIfNeeded();
    if (!env) {
      RTC_LOG(LS_ERROR) << "Failed to attach JNI thread";
      return false;
    }

    auto algorithm =
        JNI_TrustManagerFactory::Java_TrustManagerFactory_getDefaultAlgorithm(
            env);
    if (CheckAndLogJavaException(env,
                                 "TrustManagerFactory.getDefaultAlgorithm") ||
        !algorithm.obj()) {
      return false;
    }

    auto tmf = JNI_TrustManagerFactory::Java_TrustManagerFactory_getInstance(
        env, algorithm);
    if (CheckAndLogJavaException(env, "TrustManagerFactory.getInstance") ||
        !tmf.obj()) {
      return false;
    }

    jni_zero::ScopedJavaLocalRef<jobject> null_keystore;
    JNI_TrustManagerFactory::
        Java_TrustManagerFactory_init__java_security_KeyStore(env, tmf,
                                                              null_keystore);
    if (CheckAndLogJavaException(env, "TrustManagerFactory.init(null)")) {
      return false;
    }

    auto trust_managers =
        JNI_TrustManagerFactory::Java_TrustManagerFactory_getTrustManagers(env,
                                                                           tmf);
    if (CheckAndLogJavaException(env, "TrustManagerFactory.getTrustManagers") ||
        !trust_managers.obj()) {
      return false;
    }

    jsize tm_count = env->GetArrayLength(trust_managers.obj());
    jni_zero::ScopedJavaLocalRef<jobject> x509_tm;
    jclass x509_tm_class = javax_net_ssl_X509TrustManager_clazz(env);
    for (jsize i = 0; i < tm_count; ++i) {
      jobject tm = env->GetObjectArrayElement(trust_managers.obj(), i);
      jni_zero::ScopedJavaLocalRef<jobject> scoped_tm =
          jni_zero::ScopedJavaLocalRef<jobject>::Adopt(env, tm);
      if (env->IsInstanceOf(tm, x509_tm_class)) {
        x509_tm = scoped_tm;
        break;
      }
    }
    if (!x509_tm.obj()) {
      RTC_LOG(LS_ERROR) << "No X509TrustManager found";
      return false;
    }

    auto x509_string = NativeToJavaString(env, "X.509");
    auto cert_factory =
        JNI_CertificateFactory::Java_CertificateFactory_getInstance(
            env, x509_string);
    if (CheckAndLogJavaException(env, "CertificateFactory.getInstance") ||
        !cert_factory.obj()) {
      return false;
    }

    jclass x509_cert_class = java_security_cert_X509Certificate_clazz(env);
    jobjectArray cert_array = env->NewObjectArray(
        static_cast<jsize>(chain.GetSize()), x509_cert_class, nullptr);
    if (!cert_array) {
      RTC_LOG(LS_ERROR) << "Failed to allocate certificate array";
      return false;
    }
    jni_zero::ScopedJavaLocalRef<jobjectArray> scoped_cert_array =
        jni_zero::ScopedJavaLocalRef<jobjectArray>::Adopt(env, cert_array);

    for (size_t i = 0; i < chain.GetSize(); ++i) {
      const SSLCertificate& cert = chain.Get(i);
      Buffer der;
      cert.ToDER(&der);
      if (der.size() == 0) {
        RTC_LOG(LS_ERROR) << "Empty DER data at chain index " << i;
        return false;
      }
      jbyteArray der_bytes = env->NewByteArray(static_cast<jsize>(der.size()));
      if (!der_bytes) {
        RTC_LOG(LS_ERROR) << "Failed to allocate jbyteArray";
        return false;
      }
      env->SetByteArrayRegion(der_bytes, 0, static_cast<jsize>(der.size()),
                              reinterpret_cast<const jbyte*>(der.data()));
      if (CheckAndLogJavaException(env, "SetByteArrayRegion")) {
        env->DeleteLocalRef(der_bytes);
        return false;
      }
      jni_zero::ScopedJavaLocalRef<jbyteArray> scoped_der =
          jni_zero::ScopedJavaLocalRef<jbyteArray>::Adopt(env, der_bytes);
      auto bais =
          JNI_ByteArrayInputStream::Java_ByteArrayInputStream_Constructor(
              env, scoped_der);
      if (CheckAndLogJavaException(env, "ByteArrayInputStream.<init>") ||
          !bais.obj()) {
        return false;
      }
      auto x509_cert =
          JNI_CertificateFactory::Java_CertificateFactory_generateCertificate(
              env, cert_factory, bais);
      if (CheckAndLogJavaException(env, "generateCertificate") ||
          !x509_cert.obj()) {
        return false;
      }
      env->SetObjectArrayElement(cert_array, static_cast<jsize>(i),
                                 x509_cert.obj());
      if (CheckAndLogJavaException(env, "SetObjectArrayElement")) {
        return false;
      }
    }

    auto auth_type = NativeToJavaString(env, "RSA");
    JNI_X509TrustManager::Java_X509TrustManager_checkServerTrusted(
        env, x509_tm, scoped_cert_array, auth_type);
    if (CheckAndLogJavaException(env, "X509TrustManager.checkServerTrusted")) {
      RTC_LOG(LS_ERROR) << "Certificate chain NOT TRUSTED";
      return false;
    }

    // Chain trusted.
    return true;
  }
};

}  // namespace

std::unique_ptr<SSLCertificateVerifier> CreateSystemSSLCertificateVerifier() {
  return std::make_unique<AndroidSSLCertificateVerifier>();
}

}  // namespace webrtc
