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

#if defined(WEBRTC_LINUX) && !defined(WEBRTC_ANDROID)

#include <openssl/bio.h>
#include <openssl/err.h>
#include <openssl/pem.h>
#include <openssl/x509.h>
#include <openssl/x509_vfy.h>

#include <cstdio>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "absl/cleanup/cleanup.h"
#include "absl/strings/string_view.h"
#include "rtc_base/logging.h"

namespace webrtc {
namespace {

// Common locations of system root CA bundles on Linux systems. Inspired by
// Go's crypto/x509 package (crypto/x509/root_linux.go).
static const char* kCertFiles[] = {
    "/etc/ssl/certs/ca-certificates.crt",  // Debian/Ubuntu/Gentoo etc.
    "/etc/pki/tls/certs/ca-bundle.crt",    // Fedora/RHEL 6
    "/etc/ssl/ca-bundle.pem",              // OpenSUSE
    "/etc/pki/tls/cacert.pem",             // OpenELEC
    "/etc/pki/ca-trust/extracted/pem/tls-ca-bundle.pem",  // CentOS/RHEL 7
    "/etc/ssl/cert.pem",                                  // Alpine Linux
};

static const char* kCertDirectories[] = {
    "/etc/ssl/certs",      // SLES10/SLES11
    "/etc/pki/tls/certs",  // Fedora/RHEL
};

class LinuxSSLCertificateVerifier : public SSLCertificateVerifier {
 public:
  LinuxSSLCertificateVerifier() { InitStore(); }
  ~LinuxSSLCertificateVerifier() override {
    if (store_) {
      X509_STORE_free(store_);
      store_ = nullptr;
    }
  }

  bool VerifyChain(const SSLCertChain& chain) override {
    if (!store_) {
      RTC_LOG(LS_ERROR) << "Trust store not initialized";
      return false;
    }
    if (chain.GetSize() == 0) {
      RTC_LOG(LS_ERROR) << "Empty certificate chain";
      return false;
    }

    // Convert SSLCertChain to X509 stack (leaf first) for verification.
    STACK_OF(X509)* cert_chain = sk_X509_new_null();
    if (!cert_chain) {
      RTC_LOG(LS_ERROR) << "Failed to allocate X509 stack";
      return false;
    }
    auto free_stack = absl::MakeCleanup([&]() {
      while (sk_X509_num(cert_chain) > 0) {
        X509* c = sk_X509_pop(cert_chain);
        if (c)
          X509_free(c);
      }
      sk_X509_free(cert_chain);
    });

    for (size_t i = 0; i < chain.GetSize(); ++i) {
      const SSLCertificate& cert = chain.Get(i);
      Buffer der;
      cert.ToDER(&der);
      const unsigned char* ptr = der.data();
      X509* x = d2i_X509(nullptr, &ptr, static_cast<long>(der.size())); // NOLINT
      if (!x) {
        RTC_LOG(LS_ERROR) << "Failed to parse DER certificate at index " << i;
        return false;
      }
      if (!sk_X509_push(cert_chain, x)) {
        RTC_LOG(LS_ERROR) << "Failed to push certificate to stack";
        X509_free(x);
        return false;
      }
    }

    X509* leaf = sk_X509_value(cert_chain, 0);

    X509_STORE_CTX* ctx = X509_STORE_CTX_new();
    if (!ctx) {
      RTC_LOG(LS_ERROR) << "Failed to allocate X509_STORE_CTX";
      return false;
    }
    auto free_ctx = absl::MakeCleanup([&]() { X509_STORE_CTX_free(ctx); });

    if (X509_STORE_CTX_init(ctx, store_, leaf, cert_chain) != 1) {
      RTC_LOG(LS_ERROR) << "X509_STORE_CTX_init failed";
      LogLastError();
      return false;
    }

    X509_STORE_CTX_set_flags(ctx, 0);

    int ok = X509_verify_cert(ctx);
    if (ok != 1) {
      int err = X509_STORE_CTX_get_error(ctx);
      RTC_LOG(LS_WARNING) << "Certificate verification failed: "
                          << X509_verify_cert_error_string(err)
                          << " (code=" << err << ")";
      return false;
    }

    RTC_LOG(LS_INFO) << "Certificate chain verified using system roots";
    return true;
  }

 private:
  void InitStore() {
    store_ = X509_STORE_new();
    if (!store_) {
      RTC_LOG(LS_ERROR) << "Failed to create X509_STORE";
      return;
    }

    bool loaded_any = false;
    // Try bundle files first (stop after first success, like Go).
    for (const char* file : kCertFiles) {
      if (LoadFile(file)) {
        RTC_LOG(LS_INFO) << "Loaded system root bundle: " << file;
        loaded_any = true;
        break;
      }
    }

    // Also load directories (best-effort, all of them) for distros that use
    // hashed individual certs.
    for (const char* dir : kCertDirectories) {
      LoadDirectory(dir, &loaded_any);
    }

    if (!loaded_any) {
      RTC_LOG(LS_WARNING) << "Failed to load any system root certificates; "
                             "verification will likely fail";
    }
  }

  bool LoadFile(const char* path) {
    FILE* f = fopen(path, "re");
    if (!f) {
      return false;  // Silent failure; we try multiple locations.
    }
    int count = 0;
    while (true) {
      X509* cert = PEM_read_X509(f, nullptr, nullptr, nullptr);
      if (!cert) {
        // Reached end or error.
        break;
      }
      if (X509_STORE_add_cert(store_, cert) == 1) {
        ++count;
      }
      X509_free(cert);
    }
    fclose(f);
    if (count > 0) {
      RTC_LOG(LS_INFO) << "Added " << count << " certs from " << path;
      return true;
    }
    return false;
  }

  void LoadDirectory(const char* dir_path, bool* loaded_any) {
    // Use OpenSSL's convenience to load a directory of hashed certs.
    if (X509_STORE_load_locations(store_, nullptr, dir_path) == 1) {
      RTC_LOG(LS_INFO) << "Loaded cert directory: " << dir_path;
      *loaded_any = true;
    }
  }

  void LogLastError() {
    unsigned long err; // NOLINT
    while ((err = ERR_get_error()) != 0) {
      char buf[256];
      ERR_error_string_n(err, buf, sizeof(buf));
      RTC_LOG(LS_ERROR) << "OpenSSL error: " << buf;
    }
  }

  X509_STORE* store_ = nullptr;
};

}  // namespace

std::unique_ptr<SSLCertificateVerifier> CreateSystemSSLCertificateVerifier() {
  return std::make_unique<LinuxSSLCertificateVerifier>();
}

}  // namespace webrtc

#endif  // defined(__linux__) && !defined(WEBRTC_ANDROID)
