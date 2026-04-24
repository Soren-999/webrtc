/*
 *  Copyright 2026 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef P2P_BASE_TLS_PORT_H_
#define P2P_BASE_TLS_PORT_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "absl/memory/memory.h"
#include "absl/strings/string_view.h"
#include "api/candidate.h"
#include "api/environment/environment.h"
#include "api/sequence_checker.h"
#include "api/task_queue/pending_task_safety_flag.h"
#include "api/transport/stun.h"
#include "p2p/base/connection.h"
#include "p2p/base/port.h"
#include "p2p/base/stun_request.h"
#include "rtc_base/async_packet_socket.h"
#include "rtc_base/checks.h"
#include "rtc_base/containers/flat_map.h"
#include "rtc_base/net_helper.h"
#include "rtc_base/network/received_packet.h"
#include "rtc_base/network/sent_packet.h"
#include "rtc_base/socket.h"
#include "rtc_base/socket_address.h"
#include "rtc_base/ssl_certificate.h"
#include "rtc_base/weak_ptr.h"

namespace webrtc {

class TLSConnection;

// Communicates using a local TLS port.
// Only supports outgoing connections.
class TLSPort : public Port {
 public:
  static std::unique_ptr<TLSPort> Create(
      const PortParametersRef& args,
      uint16_t min_port,
      uint16_t max_port,
      const std::vector<std::string>& tls_alpn_protocols,
      const std::vector<std::string>& tls_elliptic_curves,
      SSLCertificateVerifier* tls_cert_verifier) {
    // Using `new` to access a non-public constructor.
    return absl::WrapUnique(new TLSPort(args, min_port, max_port,
                                        tls_alpn_protocols, tls_elliptic_curves,
                                        tls_cert_verifier));
  }

  ~TLSPort() override;

  Connection* CreateConnection(const Candidate& address,
                               CandidateOrigin origin) override;

  void PrepareAddress() override;

  // Options apply to outgoing connections.
  int GetOption(Socket::Option opt, int* value) override;
  int SetOption(Socket::Option opt, int value) override;
  int GetError() override;
  bool SupportsProtocol(absl::string_view protocol) const override;
  ProtocolType GetProtocol() const override;

 protected:
  TLSPort(const PortParametersRef& args,
          uint16_t min_port,
          uint16_t max_port,
          const std::vector<std::string>& tls_alpn_protocols,
          const std::vector<std::string>& tls_elliptic_curves,
          SSLCertificateVerifier* tls_cert_verifier);

  // Handles sending using the local TLS socket.
  int SendTo(const void* data,
             size_t size,
             const SocketAddress& addr,
             const AsyncSocketPacketOptions& options,
             bool payload) override;

 private:
  void OnSentPacket(AsyncPacketSocket* socket,
                    const SentPacketInfo& sent_packet) override;

  flat_map<Socket::Option, int> socket_options_;

  std::vector<std::string> tls_alpn_protocols_;
  std::vector<std::string> tls_elliptic_curves_;
  SSLCertificateVerifier* tls_cert_verifier_;

  int error_;

  friend class TLSConnection;
};

class TLSConnection : public Connection {
 public:
  // TLSConnection only supports outgoing connections.
  TLSConnection(const Environment& env,
                WeakPtr<Port> tcp_port,
                const Candidate& candidate,
                const std::vector<std::string>& tls_alpn_protocols,
                const std::vector<std::string>& tls_elliptic_curves,
                SSLCertificateVerifier* tls_cert_verifier);
  ~TLSConnection() override;

  int Send(const void* data,
           size_t size,
           const AsyncSocketPacketOptions& options) override;
  int GetError() override;

  AsyncPacketSocket* socket() { return socket_.get(); }

  // Allow test cases to overwrite the default timeout period.
  int reconnection_timeout() const { return reconnection_timeout_; }
  void set_reconnection_timeout(int timeout_in_ms) {
    reconnection_timeout_ = timeout_in_ms;
  }

 protected:
  // Set waiting_for_stun_binding_complete_ to false to allow data packets in
  // addition to what Port::OnConnectionRequestResponse does.
  void OnConnectionRequestResponse(StunRequest* req,
                                   StunMessage* response) override;

 private:
  friend class TLSPort;  // For `MaybeReconnect()`.

  // Helper function to handle the case when Ping or Send fails with error
  // related to socket close.
  void MaybeReconnect();

  void CreateOutgoingTlsSocket() RTC_RUN_ON(network_thread());

  void ConnectSocketSignals(AsyncPacketSocket* socket)
      RTC_RUN_ON(network_thread());

  void DisconnectSocketSignals(AsyncPacketSocket* socket)
      RTC_RUN_ON(network_thread());

  void OnConnect(AsyncPacketSocket* socket);
  void OnClose(AsyncPacketSocket* socket, int error);
  void OnSentPacket(AsyncPacketSocket* socket,
                    const SentPacketInfo& sent_packet);
  void OnReadPacket(AsyncPacketSocket* socket, const ReceivedIpPacket& packet);
  void OnReadyToSend(AsyncPacketSocket* socket);
  void OnDestroyed(Connection* c);

  TLSPort* tls_port() {
    RTC_DCHECK_EQ(port()->GetProtocol(), PROTO_TLS);

    return static_cast<TLSPort*>(port());
  }

  std::unique_ptr<AsyncPacketSocket> socket_;
  std::vector<std::string> tls_alpn_protocols_;
  std::vector<std::string> tls_elliptic_curves_;
  SSLCertificateVerifier* tls_cert_verifier_;
  int error_;

  // Guard against multiple outgoing tcp connection during a reconnect.
  bool connection_pending_;

  // Guard against data packets sent when we reconnect a TCP connection. During
  // reconnecting, when a new tcp connection has being made, we can't send data
  // packets out until the STUN binding is completed (i.e. the write state is
  // set to WRITABLE again by Connection::OnConnectionRequestResponse). IPC
  // socket, when receiving data packets before that, will trigger OnError which
  // will terminate the newly created connection.
  bool pretending_to_be_writable_;

  // Allow test case to overwrite the default timeout period.
  int reconnection_timeout_;

  ScopedTaskSafety network_safety_;
};

}  // namespace webrtc

#endif  // P2P_BASE_TLS_PORT_H_
