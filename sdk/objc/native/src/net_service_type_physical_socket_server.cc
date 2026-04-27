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

#include "api/sequence_checker.h"
#include "rtc_base/logging.h"
#include "rtc_base/physical_socket_server.h"
#include "rtc_base/socket.h"

namespace webrtc {

NetServiceTypePhysicalSocketServer::NetServiceTypePhysicalSocketServer(
    int net_service_type)
    : net_service_type_(net_service_type) {
  network_thread_checker_.Detach();
}

NetServiceTypePhysicalSocketServer::~NetServiceTypePhysicalSocketServer() =
    default;

Socket* NetServiceTypePhysicalSocketServer::CreateSocket(int family, int type) {
  return TagSocket(PhysicalSocketServer::CreateSocket(family, type));
}

Socket* NetServiceTypePhysicalSocketServer::WrapSocket(SOCKET s) {
  return TagSocket(PhysicalSocketServer::WrapSocket(s));
}

void NetServiceTypePhysicalSocketServer::set_net_service_type(
    int net_service_type) {
  RTC_DCHECK_RUN_ON(&network_thread_checker_);
  net_service_type_ = net_service_type;
}

Socket* NetServiceTypePhysicalSocketServer::TagSocket(Socket* socket) {
  RTC_DCHECK_RUN_ON(&network_thread_checker_);
  if (socket == nullptr) {
    return nullptr;
  }
  if (socket->SetOption(Socket::OPT_NET_SERVICE_TYPE, net_service_type_) != 0) {
    RTC_LOG(LS_WARNING) << "Failed to set SO_NET_SERVICE_TYPE="
                        << net_service_type_
                        << " on socket; error=" << socket->GetError();
  }
  return socket;
}

}  // namespace webrtc
