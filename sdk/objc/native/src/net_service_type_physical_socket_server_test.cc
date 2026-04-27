/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "sdk/objc/native/src/net_service_type_physical_socket_server.h"

#include <unistd.h>

#include <memory>
#include <tuple>

#include "rtc_base/net_helpers.h"
#include "rtc_base/socket.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

// Round-trip test: a socket produced by CreateSocket reports the same
// SO_NET_SERVICE_TYPE the server was configured with. This proves the
// option was set, not that the kernel will honor the hint at runtime.
class NetServiceTypePhysicalSocketServerTest
    : public ::testing::TestWithParam<std::tuple<int, int>> {};

TEST_P(NetServiceTypePhysicalSocketServerTest, TagsCreatedSocket) {
  const int net_service_type = std::get<0>(GetParam());
  const int socket_type = std::get<1>(GetParam());

  NetServiceTypePhysicalSocketServer server(net_service_type);
  std::unique_ptr<Socket> socket(server.CreateSocket(AF_INET, socket_type));
  ASSERT_NE(nullptr, socket);

  int value = -1;
  EXPECT_EQ(0, socket->GetOption(Socket::OPT_NET_SERVICE_TYPE, &value));
  EXPECT_EQ(net_service_type, value);
}

TEST_P(NetServiceTypePhysicalSocketServerTest, TagsWrappedSocket) {
  const int net_service_type = std::get<0>(GetParam());
  const int socket_type = std::get<1>(GetParam());

  NetServiceTypePhysicalSocketServer server(net_service_type);

  const int raw_fd = ::socket(AF_INET, socket_type, 0);
  ASSERT_GE(raw_fd, 0);
  std::unique_ptr<Socket> wrapped(server.WrapSocket(raw_fd));
  ASSERT_NE(nullptr, wrapped);

  int value = -1;
  EXPECT_EQ(0, wrapped->GetOption(Socket::OPT_NET_SERVICE_TYPE, &value));
  EXPECT_EQ(net_service_type, value);
}

INSTANTIATE_TEST_SUITE_P(
    All,
    NetServiceTypePhysicalSocketServerTest,
    ::testing::Combine(::testing::Values(NET_SERVICE_TYPE_BE,
                                         NET_SERVICE_TYPE_BK,
                                         NET_SERVICE_TYPE_SIG,
                                         NET_SERVICE_TYPE_VI,
                                         NET_SERVICE_TYPE_VO,
                                         NET_SERVICE_TYPE_RV,
                                         NET_SERVICE_TYPE_AV,
                                         NET_SERVICE_TYPE_OAM,
                                         NET_SERVICE_TYPE_RD),
                       ::testing::Values(SOCK_DGRAM, SOCK_STREAM)));

TEST(NetServiceTypePhysicalSocketServerMutationTest,
     SubsequentSocketsReflectUpdatedType) {
  NetServiceTypePhysicalSocketServer server(NET_SERVICE_TYPE_BE);

  std::unique_ptr<Socket> first(server.CreateSocket(AF_INET, SOCK_DGRAM));
  ASSERT_NE(nullptr, first);
  int value = -1;
  EXPECT_EQ(0, first->GetOption(Socket::OPT_NET_SERVICE_TYPE, &value));
  EXPECT_EQ(NET_SERVICE_TYPE_BE, value);

  server.set_net_service_type(NET_SERVICE_TYPE_VO);

  std::unique_ptr<Socket> second(server.CreateSocket(AF_INET, SOCK_DGRAM));
  ASSERT_NE(nullptr, second);
  value = -1;
  EXPECT_EQ(0, second->GetOption(Socket::OPT_NET_SERVICE_TYPE, &value));
  EXPECT_EQ(NET_SERVICE_TYPE_VO, value);

  // The first socket retains its original tag.
  value = -1;
  EXPECT_EQ(0, first->GetOption(Socket::OPT_NET_SERVICE_TYPE, &value));
  EXPECT_EQ(NET_SERVICE_TYPE_BE, value);
}

}  // namespace
}  // namespace webrtc
