/*
 *  Copyright 2017 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/ice_server_parsing.h"

#include "pc/ice_server_parsing.h"

namespace webrtc {

RTCError ParseIceServers(const PeerConnectionInterface::IceServers& servers,
                         ServerAddresses* stun_servers,
                         std::vector<RelayServerConfig>* turn_servers) {
  return ParseIceServersOrError(servers, stun_servers, turn_servers);
}

}  // namespace webrtc
