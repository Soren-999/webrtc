/*
 *  Copyright 2024 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <cstdint>
#include <memory>
#include <optional>
#include <tuple>

#include "api/candidate.h"
#include "api/crypto/crypto_options.h"
#include "api/scoped_refptr.h"
#include "api/test/create_network_emulation_manager.h"
#include "api/test/create_time_controller.h"
#include "api/test/network_emulation_manager.h"
#include "api/test/rtc_error_matchers.h"
#include "api/test/simulated_network.h"
#include "api/units/data_rate.h"
#include "api/units/time_delta.h"
#include "p2p/base/basic_packet_socket_factory.h"
#include "p2p/base/ice_transport_internal.h"
#include "p2p/base/p2p_transport_channel.h"
#include "p2p/base/port_allocator.h"
#include "p2p/base/transport_description.h"
#include "p2p/client/basic_port_allocator.h"
#include "p2p/dtls/dtls_transport.h"
#include "rtc_base/fake_clock.h"
#include "rtc_base/fake_network.h"
#include "rtc_base/rtc_certificate.h"
#include "rtc_base/socket_address.h"
#include "rtc_base/ssl_fingerprint.h"
#include "rtc_base/ssl_identity.h"
#include "rtc_base/ssl_stream_adapter.h"
#include "rtc_base/third_party/sigslot/sigslot.h"
#include "rtc_base/thread.h"
#include "rtc_base/virtual_socket_server.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/wait_until.h"

namespace {
constexpr int kDefaultTimeout = 30000;

void SetRemoteFingerprintFromCert(
    cricket::DtlsTransport& transport,
    const rtc::scoped_refptr<rtc::RTCCertificate>& cert) {
  std::unique_ptr<rtc::SSLFingerprint> fingerprint =
      rtc::SSLFingerprint::CreateFromCertificate(*cert);

  transport.SetRemoteParameters(
      fingerprint->algorithm,
      reinterpret_cast<const uint8_t*>(fingerprint->digest.data()),
      fingerprint->digest.size(), std::nullopt);
}

}  // namespace

namespace cricket {

using ::testing::IsTrue;
using ::webrtc::BuiltInNetworkBehaviorConfig;
using ::webrtc::EmulatedEndpoint;
using ::webrtc::EmulatedEndpointConfig;
using ::webrtc::EmulatedNetworkManagerInterface;
using ::webrtc::EmulatedNetworkNode;
using ::webrtc::NetworkEmulationManager;

class DtlsIceIntegrationTest : public ::testing::TestWithParam<std::tuple<
                                   /* client_piggyback= */ bool,
                                   /* server_piggyback= */ bool,
                                   rtc::SSLProtocolVersion,
                                   /* client_dtls_is_ice_controlling= */ bool>>,
                               public sigslot::has_slots<> {
 public:
  void CandidateC2S(IceTransportInternal*, const Candidate& c) {
    server_thread()->PostTask(
        [this, c = c]() { server_ice_->AddRemoteCandidate(c); });
  }
  void CandidateS2C(IceTransportInternal*, const Candidate& c) {
    client_thread()->PostTask(
        [this, c = c]() { client_ice_->AddRemoteCandidate(c); });
  }

 protected:
  DtlsIceIntegrationTest()
      : ss_(std::make_unique<rtc::VirtualSocketServer>()),
        socket_factory_(
            std::make_unique<rtc::BasicPacketSocketFactory>(ss_.get())),
        client_ice_parameters_("c_ufrag",
                               "c_icepwd_something_something",
                               false),
        server_ice_parameters_("s_ufrag",
                               "s_icepwd_something_something",
                               false),
        client_dtls_stun_piggyback_(std::get<0>(GetParam())),
        server_dtls_stun_piggyback_(std::get<1>(GetParam())) {}

  void ConfigureEmulatedNetwork() {
    network_emulation_manager_ = webrtc::CreateNetworkEmulationManager(
        {.time_mode = webrtc::TimeMode::kSimulated});

    BuiltInNetworkBehaviorConfig networkBehavior;
    networkBehavior.link_capacity = webrtc::DataRate::KilobitsPerSec(200);
    // TODO (webrtc:383141571) : Investigate why this testcase fails for
    // DTLS 1.3 delay IF 100ms
    // - unless both peers support dtls in stun, in which case it pass
    // - note: only for dtls1.3, it works for dtls1.2!
    networkBehavior.queue_delay_ms = 50;
    networkBehavior.queue_length_packets = 30;
    networkBehavior.loss_percent = 50;
    auto pair = network_emulation_manager_->CreateEndpointPairWithTwoWayRoutes(
        networkBehavior);

    client_emulated_network_manager_ = pair.first;
    server_emulated_network_manager_ = pair.second;
  }

  void Prepare() {
    auto client_certificate = rtc::RTCCertificate::Create(
        rtc::SSLIdentity::Create("test", rtc::KT_DEFAULT));
    auto server_certificate = rtc::RTCCertificate::Create(
        rtc::SSLIdentity::Create("test", rtc::KT_DEFAULT));

    if (network_emulation_manager_ == nullptr) {
      thread_ = std::make_unique<rtc::AutoSocketServerThread>(ss_.get());
    }

    client_thread()->BlockingCall([&]() {
      if (network_emulation_manager_ == nullptr) {
        client_allocator_ = std::make_unique<BasicPortAllocator>(
            &network_manager_, socket_factory_.get());
      } else {
        client_allocator_ = std::make_unique<BasicPortAllocator>(
            client_emulated_network_manager_->network_manager(),
            client_emulated_network_manager_->packet_socket_factory());
      }
      client_allocator_->set_flags(client_allocator_->flags() |
                                   cricket::PORTALLOCATOR_DISABLE_TCP);
      client_ice_ = std::make_unique<P2PTransportChannel>(
          "client_transport", 0, client_allocator_.get());
      client_dtls_ = std::make_unique<DtlsTransport>(
          client_ice_.get(), webrtc::CryptoOptions(),
          /*event_log=*/nullptr, std::get<2>(GetParam()));

      // Enable(or disable) the dtls_in_stun parameter before
      // DTLS is negotiated.
      cricket::IceConfig client_config;
      client_config.continual_gathering_policy = GATHER_CONTINUALLY;
      client_config.dtls_handshake_in_stun = client_dtls_stun_piggyback_;
      client_ice_->SetIceConfig(client_config);

      // Setup ICE.
      client_ice_->SetIceParameters(client_ice_parameters_);
      client_ice_->SetRemoteIceParameters(server_ice_parameters_);
      if (std::get<3>(GetParam())) {
        client_ice_->SetIceRole(ICEROLE_CONTROLLING);
      } else {
        client_ice_->SetIceRole(ICEROLE_CONTROLLED);
      }
      client_ice_->SignalCandidateGathered.connect(
          this, &DtlsIceIntegrationTest::CandidateC2S);

      // Setup DTLS.
      client_dtls_->SetLocalCertificate(client_certificate);
      client_dtls_->SetDtlsRole(rtc::SSL_SERVER);
      SetRemoteFingerprintFromCert(*client_dtls_.get(), server_certificate);
    });

    server_thread()->BlockingCall([&]() {
      if (network_emulation_manager_ == nullptr) {
        server_allocator_ = std::make_unique<BasicPortAllocator>(
            &network_manager_, socket_factory_.get());
      } else {
        server_allocator_ = std::make_unique<BasicPortAllocator>(
            server_emulated_network_manager_->network_manager(),
            server_emulated_network_manager_->packet_socket_factory());
      }
      server_allocator_->set_flags(server_allocator_->flags() |
                                   cricket::PORTALLOCATOR_DISABLE_TCP);

      server_ice_ = std::make_unique<P2PTransportChannel>(
          "server_transport", 0, server_allocator_.get());
      server_dtls_ = std::make_unique<DtlsTransport>(
          server_ice_.get(), webrtc::CryptoOptions(),
          /*event_log=*/nullptr, std::get<2>(GetParam()));

      cricket::IceConfig server_config;
      server_config.dtls_handshake_in_stun = server_dtls_stun_piggyback_;
      server_config.continual_gathering_policy = GATHER_CONTINUALLY;
      server_ice_->SetIceConfig(server_config);

      server_ice_->SetIceParameters(server_ice_parameters_);
      server_ice_->SetRemoteIceParameters(client_ice_parameters_);
      if (std::get<3>(GetParam())) {
        server_ice_->SetIceRole(ICEROLE_CONTROLLED);
      } else {
        server_ice_->SetIceRole(ICEROLE_CONTROLLING);
      }
      server_ice_->SignalCandidateGathered.connect(
          this, &DtlsIceIntegrationTest::CandidateS2C);

      server_dtls_->SetLocalCertificate(server_certificate);
      server_dtls_->SetDtlsRole(rtc::SSL_CLIENT);
      SetRemoteFingerprintFromCert(*server_dtls_.get(), client_certificate);
    });

    // Setup the network.
    if (network_emulation_manager_ == nullptr) {
      network_manager_.AddInterface(rtc::SocketAddress("192.168.1.1", 0));
    }

    client_thread()->BlockingCall([&]() { client_allocator_->Initialize(); });

    server_thread()->BlockingCall([&]() { server_allocator_->Initialize(); });
  }

  void TearDown() {
    client_thread()->BlockingCall([&]() {
      client_dtls_.reset();
      client_ice_.reset();
      client_allocator_.reset();
    });

    server_thread()->BlockingCall([&]() {
      server_dtls_.reset();
      server_ice_.reset();
      server_allocator_.reset();
    });
  }

  ~DtlsIceIntegrationTest() = default;

  static int CountWritableConnections(IceTransportInternal* ice) {
    IceTransportStats stats;
    ice->GetStats(&stats);
    int count = 0;
    for (const auto& con : stats.connection_infos) {
      if (con.writable) {
        count++;
      }
    }
    return count;
  }

  webrtc::WaitUntilSettings wait_until_settings() {
    if (network_emulation_manager_ == nullptr) {
      return {
          .timeout = webrtc::TimeDelta::Millis(kDefaultTimeout),
          .clock = &fake_clock_,
      };
    } else {
      return {
          .timeout = webrtc::TimeDelta::Millis(kDefaultTimeout),
          .clock = network_emulation_manager_->time_controller(),
      };
    }
  }

  rtc::Thread* client_thread() {
    if (client_emulated_network_manager_ == nullptr) {
      return thread_.get();
    } else {
      return client_emulated_network_manager_->network_thread();
    }
  }

  rtc::Thread* server_thread() {
    if (server_emulated_network_manager_ == nullptr) {
      return thread_.get();
    } else {
      return server_emulated_network_manager_->network_thread();
    }
  }

  rtc::FakeNetworkManager network_manager_;
  std::unique_ptr<rtc::VirtualSocketServer> ss_;
  std::unique_ptr<rtc::BasicPacketSocketFactory> socket_factory_;

  std::unique_ptr<webrtc::NetworkEmulationManager> network_emulation_manager_;
  webrtc::EmulatedNetworkManagerInterface* client_emulated_network_manager_ =
      nullptr;
  webrtc::EmulatedNetworkManagerInterface* server_emulated_network_manager_ =
      nullptr;

  std::unique_ptr<rtc::AutoSocketServerThread> thread_;

  std::unique_ptr<PortAllocator> client_allocator_;
  std::unique_ptr<PortAllocator> server_allocator_;

  std::unique_ptr<IceTransportInternal> client_ice_;
  std::unique_ptr<IceTransportInternal> server_ice_;

  std::unique_ptr<DtlsTransport> client_dtls_;
  std::unique_ptr<DtlsTransport> server_dtls_;

  IceParameters client_ice_parameters_;
  IceParameters server_ice_parameters_;

  bool client_dtls_stun_piggyback_;
  bool server_dtls_stun_piggyback_;

  rtc::ScopedFakeClock fake_clock_;
};

TEST_P(DtlsIceIntegrationTest, SmokeTest) {
  Prepare();
  client_ice_->MaybeStartGathering();
  server_ice_->MaybeStartGathering();

  // Note: this only reaches the pending piggybacking state.
  EXPECT_THAT(
      webrtc::WaitUntil(
          [&] { return client_dtls_->writable() && server_dtls_->writable(); },
          IsTrue(), wait_until_settings()),
      webrtc::IsRtcOk());
  EXPECT_EQ(client_dtls_->IsDtlsPiggybackSupportedByPeer(),
            client_dtls_stun_piggyback_ && server_dtls_stun_piggyback_);
  EXPECT_EQ(server_dtls_->IsDtlsPiggybackSupportedByPeer(),
            client_dtls_stun_piggyback_ && server_dtls_stun_piggyback_);

  // Validate that we can add new Connections (that become writable).
  network_manager_.AddInterface(rtc::SocketAddress("192.168.2.1", 0));
  EXPECT_THAT(webrtc::WaitUntil(
                  [&] {
                    return CountWritableConnections(client_ice_.get()) > 1 &&
                           CountWritableConnections(server_ice_.get()) > 1;
                  },
                  IsTrue(), wait_until_settings()),
              webrtc::IsRtcOk());
}

TEST_P(DtlsIceIntegrationTest, TestWithPacketLoss) {
  ConfigureEmulatedNetwork();
  Prepare();

  client_thread()->PostTask([&]() { client_ice_->MaybeStartGathering(); });

  server_thread()->PostTask([&]() { server_ice_->MaybeStartGathering(); });

  EXPECT_THAT(webrtc::WaitUntil(
                  [&] {
                    return client_thread()->BlockingCall([&]() {
                      return client_dtls_->writable();
                    }) && server_thread()->BlockingCall([&]() {
                      return server_dtls_->writable();
                    });
                  },
                  IsTrue(), wait_until_settings()),
              webrtc::IsRtcOk());

  EXPECT_EQ(client_thread()->BlockingCall([&]() {
    return client_dtls_->IsDtlsPiggybackSupportedByPeer();
  }),
            client_dtls_stun_piggyback_ && server_dtls_stun_piggyback_);
  EXPECT_EQ(server_thread()->BlockingCall([&]() {
    return server_dtls_->IsDtlsPiggybackSupportedByPeer();
  }),
            client_dtls_stun_piggyback_ && server_dtls_stun_piggyback_);
}

// Test cases are parametrized by
// * client-piggybacking-enabled,
// * server-piggybacking-enabled,
// * maximum DTLS version to use.
INSTANTIATE_TEST_SUITE_P(
    DtlsStunPiggybackingIntegrationTest,
    DtlsIceIntegrationTest,
    ::testing::Combine(testing::Bool(),
                       testing::Bool(),
                       testing::Values(rtc::SSL_PROTOCOL_DTLS_12,
                                       rtc::SSL_PROTOCOL_DTLS_13),
                       testing::Bool()));

}  // namespace cricket
