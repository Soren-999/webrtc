/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_TEST_NETWORK_EMULATION_NETWORK_DEPENDENCIES_PROVIDER_H_
#define API_TEST_NETWORK_EMULATION_NETWORK_DEPENDENCIES_PROVIDER_H_

#include <memory>

#include "absl/base/nullability.h"
#include "api/packet_socket_factory.h"

namespace rtc {
class Thread;
class SocketFactory;
class NetworkManager;
}  // namespace rtc

namespace webrtc {

class NetworkDependenciesProvider {
 public:
  virtual ~NetworkDependenciesProvider() = default;

  // Returns thread that have to be used as network thread
  // for WebRTC to properly setup network emulation. Returned thread is owned
  // by `NetworkDependenciesProvider` implementation.
  virtual absl::Nonnull<rtc::Thread*> network_thread() = 0;

  // Returns network manager that have to be injected into
  // WebRTC to properly setup network emulation. Returned manager is owned by
  // EmulatedNetworkManagerInterface implementation.
  // Deprecated in favor of injecting NetworkManager into PeerConnectionFactory
  // instead of creating and injecting BasicPortAllocator into PeerConnection.
  // TODO: bugs.webrtc.org/42232556 - Cleanup usages of this accessor in WebRTC,
  // and then deprecate or remove it.
  virtual absl::Nonnull<rtc::NetworkManager*> network_manager() = 0;

  // Returns packet socket factory that have to be injected
  // into WebRTC to properly setup network emulation. Returned factory is owned
  // by EmulatedNetworkManagerInterface implementation.
  // Deprecated in favor of injecting SocketFactory into PeerConnectionFactory
  // instead of creating and injecting BasicPortAllocator into PeerConnection.
  // TODO: bugs.webrtc.org/42232556 - Cleanup usages of this accessor in WebRTC,
  // and then deprecate or remove it.
  virtual absl::Nonnull<rtc::PacketSocketFactory*> packet_socket_factory() = 0;

  // Returns objects that have to be injected into WebRTC to properly setup
  // network emulation.
  // Returns socket factory that have to be injected into WebRTC to properly
  // setup network emulation.
  virtual absl::Nonnull<rtc::SocketFactory*> socket_factory() = 0;

  virtual absl::Nonnull<std::unique_ptr<rtc::NetworkManager>>
  ReleaseNetworkManager() = 0;
};

}  // namespace webrtc

#endif  // API_TEST_NETWORK_EMULATION_NETWORK_DEPENDENCIES_PROVIDER_H_
