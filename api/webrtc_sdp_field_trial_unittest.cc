/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <memory>
#include <string>

#include "api/environment/environment.h"
#include "api/environment/environment_factory.h"
#include "api/field_trials.h"
#include "api/jsep.h"
#include "api/webrtc_sdp.h"
#include "pc/session_description.h"
#include "test/gmock.h"
#include "test/gtest.h"

namespace webrtc {

using ::testing::HasSubstr;
using ::testing::Not;

TEST(WebRtcSdpFieldTrialTest, SdpSerializeUsesWildcardWhenFieldTrialEnabled) {
  Environment env = CreateEnvironment(
      std::make_unique<FieldTrials>("WebRTC-UseWildcardInSdp/Enabled/"));

  const std::string sdp_string =
      "v=0\r\n"
      "o=- 18446744069414584320 18446462598732840960 IN IP4 127.0.0.1\r\n"
      "s=-\r\n"
      "t=0 0\r\n"
      "m=audio 9 RTP/SAVPF 111\r\n"
      "a=rtpmap:111 opus/48000/2\r\n"
      "m=video 3457 RTP/SAVPF 101\r\n"
      "a=rtpmap:101 VP8/90000\r\n";

  std::unique_ptr<SessionDescriptionInterface> jdesc =
      SdpDeserialize(SdpType::kOffer, sdp_string);
  ASSERT_TRUE(jdesc);

  // Manually enable ccfb on the media descriptions.
  for (auto& content : jdesc->description()->contents()) {
    content.media_description()->set_rtcp_fb_ack_ccfb(true);
  }

  std::string serialized = SdpSerialize(env, *jdesc);

  // When field trial is enabled, we expect wildcard a=rtcp-fb lines.
  EXPECT_THAT(serialized, HasSubstr("a=rtcp-fb:* ack ccfb"));
  // And NOT the per-payload type lines for ccfb (which BuildRtpmap skips when
  // use_wildcard is true)
  EXPECT_THAT(serialized, Not(HasSubstr("a=rtcp-fb:111 ack ccfb")));
  EXPECT_THAT(serialized, Not(HasSubstr("a=rtcp-fb:101 ack ccfb")));
}

TEST(WebRtcSdpFieldTrialTest,
     SdpSerializeDoesNotUseWildcardWhenFieldTrialDisabled) {
  Environment env = CreateEnvironment(
      std::make_unique<FieldTrials>("WebRTC-UseWildcardInSdp/Disabled/"));

  const std::string sdp_string =
      "v=0\r\n"
      "o=- 18446744069414584320 18446462598732840960 IN IP4 127.0.0.1\r\n"
      "s=-\r\n"
      "t=0 0\r\n"
      "m=audio 9 RTP/SAVPF 111\r\n"
      "a=rtpmap:111 opus/48000/2\r\n"
      "m=video 3457 RTP/SAVPF 101\r\n"
      "a=rtpmap:101 VP8/90000\r\n";

  std::unique_ptr<SessionDescriptionInterface> jdesc =
      SdpDeserialize(SdpType::kOffer, sdp_string);
  ASSERT_TRUE(jdesc);

  // Manually enable ccfb on the media descriptions.
  for (auto& content : jdesc->description()->contents()) {
    content.media_description()->set_rtcp_fb_ack_ccfb(true);
  }

  std::string serialized = SdpSerialize(env, *jdesc);

  // When field trial is disabled, we expect per-payload type a=rtcp-fb lines.
  EXPECT_THAT(serialized, Not(HasSubstr("a=rtcp-fb:* ack ccfb")));
  EXPECT_THAT(serialized, HasSubstr("a=rtcp-fb:111 ack ccfb"));
  EXPECT_THAT(serialized, HasSubstr("a=rtcp-fb:101 ack ccfb"));
}

}  // namespace webrtc
