/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_TEST_PCLF_PEER_NETWORK_DEPENDENCIES_H_
#define API_TEST_PCLF_PEER_NETWORK_DEPENDENCIES_H_

#include <memory>

#include "absl/base/nullability.h"
#include "rtc_base/network.h"

namespace rtc {
// Forward declaration of the classes defined outside of the api to reduce
// leakage of the internal types.
class Thread;
class SocketFactory;
}  // namespace rtc

namespace webrtc {

// Provides interface to obtain all required objects to inject network layer
// into PeerConnectionFactory.
class PeerNetworkDependencies {
 public:
  virtual ~PeerNetworkDependencies() = default;

  // Returns thread that have to be used as network thread for WebRTC to
  // properly setup network. In particular, NetworkManager should be used from
  // this thread.
  virtual absl::Nonnull<rtc::Thread*> network_thread() = 0;

  // Until bugs.webrtc.org/42223331 is resolved, this function should return the
  // same as `network_thread()->socketserver()`.
  virtual absl::Nonnull<rtc::SocketFactory*> socket_factory() = 0;

  // Can be called at most once.
  virtual absl::Nonnull<std::unique_ptr<rtc::NetworkManager>>
  ReleaseNetworkManager() = 0;
};

}  // namespace webrtc

#endif  // API_TEST_PCLF_PEER_NETWORK_DEPENDENCIES_H_
