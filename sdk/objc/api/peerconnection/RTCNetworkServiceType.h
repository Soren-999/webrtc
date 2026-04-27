/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#import <Foundation/Foundation.h>

/** Traffic-class hint passed to setsockopt(SO_NET_SERVICE_TYPE) on every
 *  UDP and TCP socket created or accepted by the network thread of an
 *  RTCPeerConnectionFactory configured with this value. That covers host,
 *  srflx, and prflx candidate sockets, TURN allocation/control connections,
 *  and the eventual RTP/RTCP path. The kernel treats it as a hint, not a
 *  guarantee; if it rejects the value, the socket is returned untagged and
 *  the failure is logged.
 *
 *  The hint is fixed for the lifetime of the factory and is supported on
 *  iOS and macOS only.
 *
 *  Each case is a 1:1 alias for one of XNU's NET_SERVICE_TYPE_* constants
 *  in <sys/socket.h> (e.g. RTCNetworkServiceTypeInteractiveVoice maps to
 *  NET_SERVICE_TYPE_VO). See Apple's QA1934 for guidance on choosing one;
 *  the kernel header documents the semantics.
 *
 *  The integer values backing this enum are not API; do not persist or
 *  transmit them — use the symbolic names.
 */
typedef NS_ENUM(NSInteger, RTCNetworkServiceType) {
  RTCNetworkServiceTypeBestEffort,
  RTCNetworkServiceTypeBackground,
  RTCNetworkServiceTypeSignaling,
  RTCNetworkServiceTypeInteractiveVideo,
  RTCNetworkServiceTypeInteractiveVoice,
  RTCNetworkServiceTypeResponsiveMultimedia,
  RTCNetworkServiceTypeMultimediaStreaming,
  RTCNetworkServiceTypeOperationsAdministrationAndManagement,
  RTCNetworkServiceTypeResponsiveData,
};
