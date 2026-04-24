/*
 *  Copyright 2026 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "p2p/base/tls_port.h"

#include <cstdint>
#include <list>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "api/candidate.h"
#include "api/environment/environment.h"
#include "api/environment/environment_factory.h"
#include "api/packet_socket_factory.h"
#include "api/test/mock_packet_socket_factory.h"
#include "p2p/base/basic_packet_socket_factory.h"
#include "p2p/base/connection.h"
#include "p2p/base/ice_transport_internal.h"
#include "p2p/base/p2p_constants.h"
#include "p2p/base/port.h"
#include "rtc_base/async_packet_socket.h"
#include "rtc_base/crypto_random.h"
#include "rtc_base/net_helper.h"
#include "rtc_base/network.h"
#include "rtc_base/socket.h"
#include "rtc_base/socket_address.h"
#include "rtc_base/ssl_certificate.h"
#include "rtc_base/ssl_fingerprint.h"
#include "rtc_base/thread.h"
#include "rtc_base/virtual_socket_server.h"
#include "test/gmock.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

using ::testing::_;
using ::testing::Return;

static const SocketAddress kLocalAddr("11.11.11.11", 0);
static const SocketAddress kRemoteAddr("22.22.22.22", 443);

constexpr uint64_t kTiebreakerDefault = 44444;

// Helper: create a SHA-256 fingerprint from dummy data.
std::unique_ptr<SSLFingerprint> CreateTestFingerprint() {
  const uint8_t kDigest[] = {0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x00, 0x11,
                             0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99,
                             0xAA, 0xBB, 0xCC, 0xDD, 0xEE, 0xFF, 0x00, 0x11,
                             0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99};
  return std::make_unique<SSLFingerprint>("sha-256", kDigest);
}

class TLSPortTest : public ::testing::Test {
 public:
  TLSPortTest()
      : ss_(new VirtualSocketServer()),
        main_(ss_.get()),
        socket_factory_(ss_.get()),
        username_(CreateRandomString(ICE_UFRAG_LENGTH)),
        password_(CreateRandomString(ICE_PWD_LENGTH)) {}

  Network* MakeNetwork(const SocketAddress& addr) {
    networks_.emplace_back("unittest", "unittest", addr.ipaddr(), 32);
    networks_.back().AddIP(addr.ipaddr());
    return &networks_.back();
  }

  std::unique_ptr<TLSPort> CreateTLSPort(
      const SocketAddress& addr,
      SSLCertificateVerifier* cert_verifier = nullptr) {
    auto port = TLSPort::Create({.env = env_,
                                 .network_thread = &main_,
                                 .socket_factory = &socket_factory_,
                                 .network = MakeNetwork(addr),
                                 .ice_username_fragment = username_,
                                 .ice_password = password_},
                                0, 0,
                                /*tls_alpn_protocols=*/{},
                                /*tls_elliptic_curves=*/{}, cert_verifier);
    port->SetIceTiebreaker(kTiebreakerDefault);
    return port;
  }

  std::unique_ptr<TLSPort> CreateTLSPortWithMockFactory(
      const SocketAddress& addr,
      MockPacketSocketFactory* mock_factory,
      SSLCertificateVerifier* cert_verifier = nullptr) {
    auto port = TLSPort::Create({.env = env_,
                                 .network_thread = &main_,
                                 .socket_factory = mock_factory,
                                 .network = MakeNetwork(addr),
                                 .ice_username_fragment = username_,
                                 .ice_password = password_},
                                0, 0,
                                /*tls_alpn_protocols=*/{},
                                /*tls_elliptic_curves=*/{}, cert_verifier);
    port->SetIceTiebreaker(kTiebreakerDefault);
    return port;
  }

  // Creates a remote TLS candidate with optional fingerprint.
  Candidate MakeRemoteCandidate(
      const SocketAddress& addr,
      std::unique_ptr<SSLFingerprint> fingerprint = nullptr) {
    Candidate c(ICE_CANDIDATE_COMPONENT_RTP, TLS_PROTOCOL_NAME, addr,
                kCandidatePriority, username_, password_,
                IceCandidateType::kHost, 0, "foundation", 0, 0,
                std::move(fingerprint));
    c.set_tcptype(TCPTYPE_PASSIVE_STR);
    return c;
  }

 protected:
  static constexpr uint32_t kCandidatePriority = 2130706432U;

  const Environment env_ = CreateEnvironment();
  std::list<Network> networks_;
  std::unique_ptr<VirtualSocketServer> ss_;
  AutoSocketServerThread main_;
  BasicPacketSocketFactory socket_factory_;
  std::string username_;
  std::string password_;
};

// Tests that TLSPort only supports the TLS protocol.
TEST_F(TLSPortTest, SupportsOnlyTlsProtocol) {
  auto port = CreateTLSPort(kLocalAddr);
  EXPECT_TRUE(port->SupportsProtocol(TLS_PROTOCOL_NAME));
  EXPECT_FALSE(port->SupportsProtocol(TCP_PROTOCOL_NAME));
  EXPECT_FALSE(port->SupportsProtocol(UDP_PROTOCOL_NAME));
  EXPECT_FALSE(port->SupportsProtocol(SSLTCP_PROTOCOL_NAME));
}

// Tests that TLSPort returns PROTO_TLS.
TEST_F(TLSPortTest, GetProtocolReturnsTls) {
  auto port = CreateTLSPort(kLocalAddr);
  EXPECT_EQ(port->GetProtocol(), PROTO_TLS);
}

// Tests that PrepareAddress produces a candidate with TLS protocol and
// active tcp type.
TEST_F(TLSPortTest, PrepareAddressProducesTlsActiveCandidate) {
  auto port = CreateTLSPort(kLocalAddr);
  port->PrepareAddress();

  ASSERT_EQ(port->Candidates().size(), 1u);
  const Candidate& c = port->Candidates()[0];
  EXPECT_EQ(c.protocol(), TLS_PROTOCOL_NAME);
  EXPECT_EQ(c.tcptype(), TCPTYPE_ACTIVE_STR);
  EXPECT_EQ(c.type(), IceCandidateType::kHost);
  EXPECT_EQ(c.address().ipaddr(), kLocalAddr.ipaddr());
}

// Tests that socket options are stored locally (since we don't have a
// persistent socket at the port level).
TEST_F(TLSPortTest, SetAndGetOptions) {
  auto port = CreateTLSPort(kLocalAddr);

  // TCP_NODELAY is set by default in the constructor.
  int value = -1;
  EXPECT_EQ(port->GetOption(Socket::OPT_NODELAY, &value), 0);
  EXPECT_EQ(value, 1);

  // Set and get a different option.
  EXPECT_EQ(port->SetOption(Socket::OPT_SNDBUF, 4096), 0);
  EXPECT_EQ(port->GetOption(Socket::OPT_SNDBUF, &value), 0);
  EXPECT_EQ(value, 4096);

  // Getting an option that was never set should fail.
  EXPECT_EQ(port->GetOption(Socket::OPT_RCVBUF, &value), -1);
}

// Tests that CreateConnection rejects incoming connections
// (ORIGIN_THIS_PORT and ORIGIN_OTHER_PORT).
TEST_F(TLSPortTest, RejectsIncomingConnections) {
  auto port = CreateTLSPort(kLocalAddr);
  port->PrepareAddress();

  Candidate remote = MakeRemoteCandidate(kRemoteAddr);

  EXPECT_EQ(port->CreateConnection(remote, Port::ORIGIN_THIS_PORT), nullptr);
  EXPECT_EQ(port->CreateConnection(remote, Port::ORIGIN_OTHER_PORT), nullptr);
}

// Tests that CreateConnection rejects non-TLS protocol candidates.
TEST_F(TLSPortTest, RejectsNonTlsCandidate) {
  auto port = CreateTLSPort(kLocalAddr);
  port->PrepareAddress();

  Candidate udp_candidate(ICE_CANDIDATE_COMPONENT_RTP, UDP_PROTOCOL_NAME,
                          kRemoteAddr, kCandidatePriority, username_, password_,
                          IceCandidateType::kHost, 0, "foundation");
  EXPECT_EQ(port->CreateConnection(udp_candidate, Port::ORIGIN_MESSAGE),
            nullptr);
}

// Tests that CreateConnection rejects active-only candidates (port 0).
TEST_F(TLSPortTest, RejectsActiveOnlyCandidate) {
  auto port = CreateTLSPort(kLocalAddr);
  port->PrepareAddress();

  SocketAddress active_addr("22.22.22.22", 0);
  Candidate active_cand(ICE_CANDIDATE_COMPONENT_RTP, TLS_PROTOCOL_NAME,
                        active_addr, kCandidatePriority, username_, password_,
                        IceCandidateType::kHost, 0, "foundation");
  active_cand.set_tcptype(TCPTYPE_ACTIVE_STR);
  EXPECT_EQ(port->CreateConnection(active_cand, Port::ORIGIN_MESSAGE), nullptr);
}

// Tests that CreateConnection accepts a valid remote TLS candidate.
// The connection object should be created even though the underlying
// TLS socket creation will fail (VirtualSocketServer doesn't support TLS).
TEST_F(TLSPortTest, AcceptsValidRemoteTlsCandidate) {
  auto port = CreateTLSPort(kLocalAddr);
  port->PrepareAddress();

  Candidate remote = MakeRemoteCandidate(kRemoteAddr);
  Connection* conn = port->CreateConnection(remote, Port::ORIGIN_MESSAGE);
  // Connection is created (socket creation may fail in VSS,
  // but the Connection object itself is valid).
  EXPECT_NE(conn, nullptr);
}

// Tests that CreateConnection passes the fingerprint from the remote candidate
// to the TLS socket options via CreateClientTcpSocket.
TEST_F(TLSPortTest, ConnectionPassesFingerprintToSocketFactory) {
  MockPacketSocketFactory mock_factory;

  // Capture the PacketSocketTcpOptions passed to CreateClientTcpSocket.
  const SSLFingerprint* captured_fingerprint = nullptr;
  int captured_opts = 0;
  EXPECT_CALL(mock_factory, CreateClientTcpSocket(_, _, _, _))
      .WillOnce([&](const Environment&, const SocketAddress&,
                    const SocketAddress&,
                    const PacketSocketTcpOptions& tcp_options)
                    -> std::unique_ptr<AsyncPacketSocket> {
        captured_opts = tcp_options.opts;
        captured_fingerprint = tcp_options.tls_expected_fingerprint;
        return nullptr;  // Socket creation "fails" — that's fine for this test.
      });

  auto port = CreateTLSPortWithMockFactory(kLocalAddr, &mock_factory);
  port->PrepareAddress();

  auto fp = CreateTestFingerprint();
  const SSLFingerprint* fp_raw = fp.get();
  Candidate remote = MakeRemoteCandidate(kRemoteAddr, std::move(fp));
  // CreateConnection triggers CreateOutgoingTlsSocket internally.
  port->CreateConnection(remote, Port::ORIGIN_MESSAGE);

  EXPECT_EQ(captured_opts, PacketSocketFactory::OPT_TLS_WITH_FINGERPRINT);
  ASSERT_NE(captured_fingerprint, nullptr);
  EXPECT_EQ(*captured_fingerprint, *fp_raw);
}

// Tests that CreateConnection with no fingerprint still passes
// OPT_TLS_WITH_FINGERPRINT and a null fingerprint pointer.
TEST_F(TLSPortTest, ConnectionWithoutFingerprintPassesNull) {
  MockPacketSocketFactory mock_factory;

  const SSLFingerprint* captured_fingerprint =
      reinterpret_cast<const SSLFingerprint*>(0xDEAD);  // sentinel
  int captured_opts = 0;
  EXPECT_CALL(mock_factory, CreateClientTcpSocket(_, _, _, _))
      .WillOnce([&](const Environment&, const SocketAddress&,
                    const SocketAddress&,
                    const PacketSocketTcpOptions& tcp_options)
                    -> std::unique_ptr<AsyncPacketSocket> {
        captured_opts = tcp_options.opts;
        captured_fingerprint = tcp_options.tls_expected_fingerprint;
        return nullptr;
      });

  auto port = CreateTLSPortWithMockFactory(kLocalAddr, &mock_factory);
  port->PrepareAddress();

  Candidate remote = MakeRemoteCandidate(kRemoteAddr);
  port->CreateConnection(remote, Port::ORIGIN_MESSAGE);

  EXPECT_EQ(captured_opts, PacketSocketFactory::OPT_TLS_WITH_FINGERPRINT);
  EXPECT_EQ(captured_fingerprint, nullptr);
}

// Tests that ALPN protocols and elliptic curves are passed through to the
// socket factory.
TEST_F(TLSPortTest, AlpnAndCurvesPassedToSocketFactory) {
  MockPacketSocketFactory mock_factory;

  std::vector<std::string> captured_alpn;
  std::vector<std::string> captured_curves;
  EXPECT_CALL(mock_factory, CreateClientTcpSocket(_, _, _, _))
      .WillOnce([&](const Environment&, const SocketAddress&,
                    const SocketAddress&,
                    const PacketSocketTcpOptions& tcp_options)
                    -> std::unique_ptr<AsyncPacketSocket> {
        captured_alpn = tcp_options.tls_alpn_protocols;
        captured_curves = tcp_options.tls_elliptic_curves;
        return nullptr;
      });

  // Create port with specific ALPN and curves.
  auto port = TLSPort::Create({.env = env_,
                               .network_thread = &main_,
                               .socket_factory = &mock_factory,
                               .network = MakeNetwork(kLocalAddr),
                               .ice_username_fragment = username_,
                               .ice_password = password_},
                              0, 0,
                              /*tls_alpn_protocols=*/{"h2", "http/1.1"},
                              /*tls_elliptic_curves=*/{"X25519", "P-256"},
                              /*tls_cert_verifier=*/nullptr);
  port->SetIceTiebreaker(kTiebreakerDefault);
  port->PrepareAddress();

  Candidate remote = MakeRemoteCandidate(kRemoteAddr);
  port->CreateConnection(remote, Port::ORIGIN_MESSAGE);

  ASSERT_EQ(captured_alpn.size(), 2u);
  EXPECT_EQ(captured_alpn[0], "h2");
  EXPECT_EQ(captured_alpn[1], "http/1.1");

  ASSERT_EQ(captured_curves.size(), 2u);
  EXPECT_EQ(captured_curves[0], "X25519");
  EXPECT_EQ(captured_curves[1], "P-256");
}

// Tests that TLSPort type preference is HOST_TLS.
TEST_F(TLSPortTest, CandidateTypePreferenceIsHostTls) {
  auto port = CreateTLSPort(kLocalAddr);
  port->PrepareAddress();

  ASSERT_EQ(port->Candidates().size(), 1u);
  // The type preference is embedded in the priority:
  // priority = (type_pref << 24) | (local_pref << 8) | (256 - component)
  uint32_t type_pref = port->Candidates()[0].priority() >> 24;
  EXPECT_EQ(type_pref, static_cast<uint32_t>(ICE_TYPE_PREFERENCE_HOST_TLS));
}

// Tests that sending via a connection with a failed socket returns an error.
TEST_F(TLSPortTest, SendOnConnectionWithFailedSocketReturnsError) {
  auto port = CreateTLSPort(kLocalAddr);
  port->PrepareAddress();

  Candidate remote = MakeRemoteCandidate(kRemoteAddr);
  Connection* conn = port->CreateConnection(remote, Port::ORIGIN_MESSAGE);
  ASSERT_NE(conn, nullptr);
  // The socket creation fails (no real socket factory wired), so Send
  // should return a negative value.
  int result = conn->Send("hello", 5, AsyncSocketPacketOptions());
  EXPECT_LT(result, 0);
}

// Tests that MaybeReconnect is a no-op when already connected.
TEST_F(TLSPortTest, MaybeReconnectNoOpWhenConnected) {
  MockPacketSocketFactory mock_factory;

  // CreateOutgoingTlsSocket is called once during CreateConnection.
  // If MaybeReconnect were incorrectly called, it would call it again.
  EXPECT_CALL(mock_factory, CreateClientTcpSocket(_, _, _, _))
      .Times(1)
      .WillOnce([](const Environment&, const SocketAddress&,
                   const SocketAddress&, const PacketSocketTcpOptions&)
                    -> std::unique_ptr<AsyncPacketSocket> { return nullptr; });

  auto port = CreateTLSPortWithMockFactory(kLocalAddr, &mock_factory);
  port->PrepareAddress();

  Candidate remote = MakeRemoteCandidate(kRemoteAddr);
  Connection* conn = port->CreateConnection(remote, Port::ORIGIN_MESSAGE);
  ASSERT_NE(conn, nullptr);
  // Connection was created but socket failed. MaybeReconnect called via Send
  // would try to reconnect. But since connection_pending_ was already set
  // (from the failed CreateOutgoingTlsSocket), MaybeReconnect should be a
  // no-op and CreateClientTcpSocket should not be called again.
  conn->Send("test", 4, AsyncSocketPacketOptions());
}

}  // namespace

// VerifyCandidate tests for TLS candidate validation.
// These are outside the anonymous namespace to access VerifyCandidate.
TEST(VerifyCandidateTlsTest, TlsActiveCandidateWithDiscardPortIsValid) {
  // TLS active candidates use port 9 (DISCARD_PORT), which is < 1024.
  // VerifyCandidate should allow them just like TCP active candidates.
  Candidate cand(ICE_CANDIDATE_COMPONENT_RTP, TLS_PROTOCOL_NAME,
                 SocketAddress("11.11.11.11", 9), 100, "", "",
                 IceCandidateType::kHost, 0, "foundation");
  cand.set_tcptype(TCPTYPE_ACTIVE_STR);
  EXPECT_TRUE(VerifyCandidate(cand).ok());
}

TEST(VerifyCandidateTlsTest, TlsActiveCandidateWithPort0IsValid) {
  Candidate cand(ICE_CANDIDATE_COMPONENT_RTP, TLS_PROTOCOL_NAME,
                 SocketAddress("11.11.11.11", 0), 100, "", "",
                 IceCandidateType::kHost, 0, "foundation");
  cand.set_tcptype(TCPTYPE_ACTIVE_STR);
  EXPECT_TRUE(VerifyCandidate(cand).ok());
}

TEST(VerifyCandidateTlsTest, TlsPassiveCandidateOnPort443PrivateIpIsValid) {
  // TLS candidates are allowed on port 443 with private IPs.
  Candidate cand(ICE_CANDIDATE_COMPONENT_RTP, TLS_PROTOCOL_NAME,
                 SocketAddress("192.168.1.5", 443), 100, "", "",
                 IceCandidateType::kHost, 0, "foundation");
  cand.set_tcptype(TCPTYPE_PASSIVE_STR);
  EXPECT_TRUE(VerifyCandidate(cand).ok());
}

TEST(VerifyCandidateTlsTest, TcpCandidateOnPort443PrivateIpIsRejected) {
  // TCP candidates on port 443 with private IPs should still be rejected.
  Candidate cand(ICE_CANDIDATE_COMPONENT_RTP, TCP_PROTOCOL_NAME,
                 SocketAddress("192.168.1.5", 443), 100, "", "",
                 IceCandidateType::kHost, 0, "foundation");
  cand.set_tcptype(TCPTYPE_PASSIVE_STR);
  EXPECT_FALSE(VerifyCandidate(cand).ok());
}

TEST(VerifyCandidateTlsTest, TlsCandidateOnPort443PublicIpIsValid) {
  Candidate cand(ICE_CANDIDATE_COMPONENT_RTP, TLS_PROTOCOL_NAME,
                 SocketAddress("8.8.8.8", 443), 100, "", "",
                 IceCandidateType::kHost, 0, "foundation");
  cand.set_tcptype(TCPTYPE_PASSIVE_STR);
  EXPECT_TRUE(VerifyCandidate(cand).ok());
}

}  // namespace webrtc
