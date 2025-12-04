/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef API_DTLS_SRTP_TRANSPORT_FACTORY_H_
#define API_DTLS_SRTP_TRANSPORT_FACTORY_H_

#include <memory>
#include <string>

namespace webrtc {

class DtlsSrtpTransport;
class DtlsTransportInternal;

class DtlsSrtpTransportFactory {
 public:
  virtual ~DtlsSrtpTransportFactory() = default;
  virtual std::unique_ptr<DtlsSrtpTransport> CreateDtlsSrtpTransport(
      const std::string& transport_name,
      DtlsTransportInternal* rtp_dtls_transport,
      DtlsTransportInternal* rtcp_dtls_transport) = 0;
};

}  // namespace webrtc

#endif  // API_DTLS_SRTP_TRANSPORT_FACTORY_H_
