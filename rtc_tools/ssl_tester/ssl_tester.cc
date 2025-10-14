/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

// CLI program that tests SSL connection open using OpenSSLAdapter.

#include <absl/cleanup/cleanup.h>

#include <memory>

#include "absl/flags/flag.h"
#include "absl/flags/parse.h"
#include "absl/flags/usage.h"
#include "api/units/time_delta.h"
#include "rtc_base/logging.h"
#include "rtc_base/openssl_adapter.h"
#include "rtc_base/physical_socket_server.h"
#include "rtc_base/socket.h"
#include "rtc_base/socket_address.h"
#include "rtc_base/thread.h"
#include "rtc_base/time_utils.h"
#include "rtc_tools/ssl_tester/ssl_certificate_verifier_factory.h"

ABSL_FLAG(std::string,
          hostname,
          "valid.sfg2.demo.amazontrust.com",
          "Hostname to connect to");
ABSL_FLAG(int, port, 443, "Port to connect to");
ABSL_FLAG(bool, custom_cert_verifier, true, "Use custom cert verifier");
ABSL_FLAG(int, timeout_ms, 10000, "Timeout in milliseconds for SSL handshake");

namespace {

class SSLConnectionHandler : public sigslot::has_slots<> {
 public:
  explicit SSLConnectionHandler(const std::string& hostname)
      : hostname_(hostname) {}

  void OnConnectEvent(webrtc::Socket* socket) {
    RTC_LOG(LS_INFO) << "OnConnectEvent - Socket state: " << socket->GetState();

    webrtc::OpenSSLAdapter* ssl_socket =
        static_cast<webrtc::OpenSSLAdapter*>(socket);

    if (!ssl_started_ &&
        ssl_socket->GetState() == webrtc::Socket::CS_CONNECTED) {
      ssl_started_ = true;
      RTC_LOG(LS_INFO) << "TCP connected, starting SSL handshake...";
      int result = ssl_socket->StartSSL(hostname_);
      if (result != 0) {
        RTC_LOG(LS_ERROR) << "StartSSL failed with error: " << result;
        has_error_ = true;
      }
    } else if (ssl_started_ &&
               ssl_socket->GetState() == webrtc::Socket::CS_CONNECTED) {
      RTC_LOG(LS_INFO) << "SSL handshake completed!";
      ssl_connected_ = true;
    }
  }

  void OnReadEvent(webrtc::Socket* socket) {
    RTC_LOG(LS_INFO) << "OnReadEvent - Socket state: " << socket->GetState();
    if (ssl_started_ && !ssl_connected_) {
      RTC_LOG(LS_INFO) << "SSL handshake completed via ReadEvent!";
      ssl_connected_ = true;
    }
  }

  void OnCloseEvent(webrtc::Socket* socket, int err) {
    RTC_LOG(LS_INFO) << "OnCloseEvent - error: " << err
                     << ", state: " << socket->GetState();
    if (err != 0) {
      has_error_ = true;
    }
  }

  bool IsSSLConnected() const { return ssl_connected_; }
  bool HasError() const { return has_error_; }

 private:
  const std::string hostname_;
  bool ssl_started_ = false;
  bool ssl_connected_ = false;
  bool has_error_ = false;
};

class SSLConnectionTester {
 public:
  SSLConnectionTester(webrtc::SocketServer* socket_server,
                      const std::string& hostname,
                      int port,
                      bool use_custom_cert_verifier)
      : socket_server_(socket_server),
        hostname_(hostname),
        port_(port),
        use_custom_cert_verifier_(use_custom_cert_verifier) {}

  bool Connect() {
    webrtc::SocketAddress addr(hostname_, port_);
    RTC_LOG(LS_INFO) << "Connecting to: " << addr.ToString();

    std::unique_ptr<webrtc::Socket> socket(
        socket_server_->CreateSocket(AF_INET, SOCK_STREAM));
    if (!socket) {
      RTC_LOG(LS_ERROR) << "Failed to create socket";
      return false;
    }

    if (use_custom_cert_verifier_) {
      RTC_LOG(LS_INFO) << "Using System SSL Certificate Verifier";
      cert_verifier_ = webrtc::CreateSystemSSLCertificateVerifier();
    }

    ssl_socket_ = std::make_unique<webrtc::OpenSSLAdapter>(
        socket.release(), nullptr, cert_verifier_.get());
    ssl_socket_->SetRole(webrtc::SSL_CLIENT);

    handler_ = std::make_unique<SSLConnectionHandler>(hostname_);
    ssl_socket_->SignalConnectEvent.connect(
        handler_.get(), &SSLConnectionHandler::OnConnectEvent);
    ssl_socket_->SignalReadEvent.connect(handler_.get(),
                                         &SSLConnectionHandler::OnReadEvent);
    ssl_socket_->SignalCloseEvent.connect(handler_.get(),
                                          &SSLConnectionHandler::OnCloseEvent);

    RTC_LOG(LS_INFO) << "Initiating TCP connection...";
    int connect_result = ssl_socket_->Connect(addr);
    if (connect_result != 0 && !ssl_socket_->IsBlocking()) {
      RTC_LOG(LS_ERROR) << "Connect failed with error: " << connect_result;
      return false;
    }

    return true;
  }

  webrtc::Socket::ConnState GetState() const {
    return ssl_socket_ ? ssl_socket_->GetState() : webrtc::Socket::CS_CLOSED;
  }

  bool IsSSLConnected() const {
    return handler_ ? handler_->IsSSLConnected() : false;
  }

  bool HasError() const { return handler_ ? handler_->HasError() : false; }

  void Cleanup() {
    handler_.reset();
    ssl_socket_.reset();
    cert_verifier_.reset();
  }

 private:
  webrtc::SocketServer* socket_server_;
  std::string hostname_;
  int port_;
  bool use_custom_cert_verifier_;

  std::unique_ptr<webrtc::OpenSSLAdapter> ssl_socket_;
  std::unique_ptr<webrtc::SSLCertificateVerifier> cert_verifier_;
  std::unique_ptr<SSLConnectionHandler> handler_;
};

}  // namespace

int main(int argc, char* argv[]) {
  absl::SetProgramUsageMessage(
      "Tests SSL connection to a server.\n"
      "Example Usage:\n"
      "./ssl_tester --hostname=www.google.com --port=443\n");
  absl::ParseCommandLine(argc, argv);

  const std::string hostname = absl::GetFlag(FLAGS_hostname);
  const int port = absl::GetFlag(FLAGS_port);
  const bool use_custom_cert_verifier =
      absl::GetFlag(FLAGS_custom_cert_verifier);
  const int timeout_ms = absl::GetFlag(FLAGS_timeout_ms);

  webrtc::LogMessage::LogToDebug(webrtc::LS_VERBOSE);
  RTC_LOG(LS_INFO) << "Testing SSL connection to " << hostname << ":" << port
                   << " with custom_cert_verifier="
                   << (use_custom_cert_verifier ? "true" : "false")
                   << ", timeout=" << timeout_ms << "ms";

  if (!webrtc::OpenSSLAdapter::InitializeSSL()) {
    RTC_LOG(LS_ERROR) << "Failed to initialize OpenSSL";
    return 1;
  }

  webrtc::PhysicalSocketServer socket_server;
  webrtc::AutoSocketServerThread thread(&socket_server);

  SSLConnectionTester tester(&socket_server, hostname, port,
                             use_custom_cert_verifier);
  if (!tester.Connect()) {
    RTC_LOG(LS_ERROR) << "Failed to initiate connection";
    return 1;
  }

  RTC_LOG(LS_INFO) << "Waiting for SSL handshake to complete...";
  const int64_t start_time_ms = webrtc::SystemTimeMillis();
  bool success = false;

  while (webrtc::SystemTimeMillis() < start_time_ms + timeout_ms) {
    if (tester.IsSSLConnected()) {
      RTC_LOG(LS_INFO) << "SSL handshake completed successfully!";
      success = true;
      break;
    } else if (tester.HasError()) {
      RTC_LOG(LS_ERROR) << "Error during connection/handshake";
      break;
    } else if (tester.GetState() == webrtc::Socket::CS_CLOSED) {
      RTC_LOG(LS_ERROR) << "Connection closed during handshake";
      break;
    }

    webrtc::Thread::Current()->ProcessMessages(1);
  }

  if (!success) {
    RTC_LOG(LS_ERROR) << "SSL handshake failed or timed out. State: "
                      << tester.GetState()
                      << ", SSL connected: " << tester.IsSSLConnected()
                      << ", Has error: " << tester.HasError();
  }

  tester.Cleanup();

  return success ? 0 : 1;
}
