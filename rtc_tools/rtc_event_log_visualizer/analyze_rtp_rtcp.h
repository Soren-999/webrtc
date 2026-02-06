/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef RTC_TOOLS_RTC_EVENT_LOG_VISUALIZER_ANALYZE_RTP_RTCP_H_
#define RTC_TOOLS_RTC_EVENT_LOG_VISUALIZER_ANALYZE_RTP_RTCP_H_

#include "modules/rtp_rtcp/source/rtcp_packet/report_block.h"

namespace webrtc {

float GetHighestSeqNumber(const rtcp::ReportBlock& block);
float GetFractionLost(const rtcp::ReportBlock& block);
float GetCumulativeLost(const rtcp::ReportBlock& block);
float DelaySinceLastSr(const rtcp::ReportBlock& block);

}  // namespace webrtc

#endif  // RTC_TOOLS_RTC_EVENT_LOG_VISUALIZER_ANALYZE_RTP_RTCP_H_
