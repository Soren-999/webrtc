/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef SDK_OBJC_NATIVE_SRC_NET_SERVICE_TYPE_PHYSICAL_SOCKET_SERVER_H_
#define SDK_OBJC_NATIVE_SRC_NET_SERVICE_TYPE_PHYSICAL_SOCKET_SERVER_H_

#include "api/sequence_checker.h"
#include "rtc_base/physical_socket_server.h"
#include "rtc_base/socket.h"
#include "rtc_base/thread_annotations.h"

namespace webrtc {

// PhysicalSocketServer that stamps every socket it produces (both
// connect-initiated and accept-initiated) with SO_NET_SERVICE_TYPE. If the
// kernel rejects the hint, the failure is logged and the un-tagged socket
// is returned. The traffic-class value is mutable; all access (creation,
// tagging, mutation) must happen on the network thread.
class NetServiceTypePhysicalSocketServer final : public PhysicalSocketServer {
 public:
  // `net_service_type` must be a valid XNU NET_SERVICE_TYPE_* constant
  // (see <sys/socket.h>).
  explicit NetServiceTypePhysicalSocketServer(int net_service_type);
  ~NetServiceTypePhysicalSocketServer() override;

  NetServiceTypePhysicalSocketServer(
      const NetServiceTypePhysicalSocketServer&) = delete;
  NetServiceTypePhysicalSocketServer& operator=(
      const NetServiceTypePhysicalSocketServer&) = delete;

  Socket* CreateSocket(int family, int type) override;
  Socket* WrapSocket(SOCKET s) override;

  // Updates the value applied to subsequently created or accepted sockets.
  // Must be invoked on the network thread.
  void set_net_service_type(int net_service_type);

 private:
  // Applies SO_NET_SERVICE_TYPE to `socket` (taking ownership) and returns it.
  // Passes nullptr through unchanged. SetOption failures are logged.
  Socket* TagSocket(Socket* socket);

  SequenceChecker network_thread_checker_;
  int net_service_type_ RTC_GUARDED_BY(network_thread_checker_);
};

}  // namespace webrtc

#endif  // SDK_OBJC_NATIVE_SRC_NET_SERVICE_TYPE_PHYSICAL_SOCKET_SERVER_H_
