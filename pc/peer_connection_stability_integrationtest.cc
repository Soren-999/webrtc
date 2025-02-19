/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

// Integration tests that verify that certain properties remain the same
// over time.
// It is expected that these tests will have to be par

#include <stdint.h>

#include <string>
#include <vector>

#include "absl/strings/str_cat.h"
#include "api/jsep.h"
#include "api/peer_connection_interface.h"
#include "api/test/rtc_error_matchers.h"
#include "pc/session_description.h"
#include "pc/test/integration_test_helpers.h"
#include "rtc_base/strings/string_builder.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/wait_until.h"

namespace webrtc {

namespace {

using ::testing::ElementsAreArray;

class PeerConnectionIntegrationTest : public PeerConnectionIntegrationBaseTest {
 protected:
  PeerConnectionIntegrationTest()
      : PeerConnectionIntegrationBaseTest(SdpSemantics::kUnifiedPlan) {}

  std::vector<std::string> CodecList(
      const SessionDescriptionInterface& desc_interface) {
    std::vector<std::string> results;
    int media_section_counter = 0;
    const cricket::SessionDescription* desc = desc_interface.description();
    for (auto& content : desc->contents()) {
      ++media_section_counter;
      const auto* media_description = content.media_description();
      const auto& codecs = media_description->codecs();
      for (const auto& codec : codecs) {
        rtc::StringBuilder str;
        str << media_section_counter << " " << absl::StrCat(codec);
        results.push_back(str.Release());
      }
    }
    return results;
  }
};

TEST_F(PeerConnectionIntegrationTest, BasicOfferAnswerPayloadTypesStable) {
  ASSERT_TRUE(CreatePeerConnectionWrappers());
  ConnectFakeSignaling();
  caller()->AddAudioVideoTracks();
  callee()->AddAudioVideoTracks();
  // Start offer/answer exchange and wait for it to complete.
  caller()->CreateAndSetAndSignalOffer();

  ASSERT_THAT(
      WaitUntil([&] { return SignalingStateStable(); }, ::testing::IsTrue()),
      IsRtcOk());

  // Extract PT and codec from all media sections, and check that they
  // are stable (what was expected).
  // Maintenance: In order to get a new golden set of strings, make the list
  // empty and run. Gmock will output a valid C++ array initializer for you.
  std::vector<std::string> caller_local = {
      "1 [111:audio/opus/48000/2;minptime=10;useinbandfec=1]",
      "1 [63:audio/red/48000/2;=111/111]",
      "1 [9:audio/G722/8000/1]",
      "1 [0:audio/PCMU/8000/1]",
      "1 [8:audio/PCMA/8000/1]",
      "1 [13:audio/CN/8000/1]",
      "1 [110:audio/telephone-event/48000/1]",
      "1 [126:audio/telephone-event/8000/1]",
      "2 [96:video/VP8/90000/0]",
      "2 [97:video/rtx/90000/0;apt=96]",
      "2 "
      "[103:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "42001f]",
      "2 [104:video/rtx/90000/0;apt=103]",
      "2 "
      "[107:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "42001f]",
      "2 [108:video/rtx/90000/0;apt=107]",
      "2 "
      "[109:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "42e01f]",
      "2 [114:video/rtx/90000/0;apt=109]",
      "2 "
      "[115:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "42e01f]",
      "2 [116:video/rtx/90000/0;apt=115]",
      "2 "
      "[117:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "4d001f]",
      "2 [118:video/rtx/90000/0;apt=117]",
      "2 "
      "[39:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "4d001f]",
      "2 [40:video/rtx/90000/0;apt=39]",
      "2 [45:video/AV1/90000/0;level-idx=5;profile=0;tier=0]",
      "2 [46:video/rtx/90000/0;apt=45]",
      "2 [98:video/VP9/90000/0;profile-id=0]",
      "2 [99:video/rtx/90000/0;apt=98]",
      "2 [100:video/VP9/90000/0;profile-id=2]",
      "2 [101:video/rtx/90000/0;apt=100]",
      "2 [119:video/red/90000/0]",
      "2 [120:video/rtx/90000/0;apt=119]",
      "2 [121:video/ulpfec/90000/0]"};
  EXPECT_THAT(CodecList(*caller()->pc()->local_description()),
              ElementsAreArray(caller_local));
  std::vector<std::string> caller_remote = {
      "1 [111:audio/opus/48000/2;minptime=10;useinbandfec=1]",
      "1 [63:audio/red/48000/2;=111/111]",
      "1 [9:audio/G722/8000/1]",
      "1 [0:audio/PCMU/8000/1]",
      "1 [8:audio/PCMA/8000/1]",
      "1 [13:audio/CN/8000/1]",
      "1 [110:audio/telephone-event/48000/1]",
      "1 [126:audio/telephone-event/8000/1]",
      "2 [96:video/VP8/90000/0]",
      "2 [97:video/rtx/90000/0;apt=96]",
      "2 "
      "[103:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "42001f]",
      "2 [104:video/rtx/90000/0;apt=103]",
      "2 "
      "[107:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "42001f]",
      "2 [108:video/rtx/90000/0;apt=107]",
      "2 "
      "[109:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "42e01f]",
      "2 [114:video/rtx/90000/0;apt=109]",
      "2 "
      "[115:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "42e01f]",
      "2 [116:video/rtx/90000/0;apt=115]",
      "2 "
      "[117:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "4d001f]",
      "2 [118:video/rtx/90000/0;apt=117]",
      "2 "
      "[39:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "4d001f]",
      "2 [40:video/rtx/90000/0;apt=39]",
      "2 [45:video/AV1/90000/0;level-idx=5;profile=0;tier=0]",
      "2 [46:video/rtx/90000/0;apt=45]",
      "2 [98:video/VP9/90000/0;profile-id=0]",
      "2 [99:video/rtx/90000/0;apt=98]",
      "2 [100:video/VP9/90000/0;profile-id=2]",
      "2 [101:video/rtx/90000/0;apt=100]",
      "2 [119:video/red/90000/0]",
      "2 [120:video/rtx/90000/0;apt=119]",
      "2 [121:video/ulpfec/90000/0]"};
  EXPECT_THAT(CodecList(*caller()->pc()->remote_description()),
              ElementsAreArray(caller_remote));
  std::vector<std::string> callee_local = {
      "1 [111:audio/opus/48000/2;minptime=10;useinbandfec=1]",
      "1 [63:audio/red/48000/2;=111/111]",
      "1 [9:audio/G722/8000/1]",
      "1 [0:audio/PCMU/8000/1]",
      "1 [8:audio/PCMA/8000/1]",
      "1 [13:audio/CN/8000/1]",
      "1 [110:audio/telephone-event/48000/1]",
      "1 [126:audio/telephone-event/8000/1]",
      "2 [96:video/VP8/90000/0]",
      "2 [97:video/rtx/90000/0;apt=96]",
      "2 "
      "[103:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "42001f]",
      "2 [104:video/rtx/90000/0;apt=103]",
      "2 "
      "[107:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "42001f]",
      "2 [108:video/rtx/90000/0;apt=107]",
      "2 "
      "[109:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "42e01f]",
      "2 [114:video/rtx/90000/0;apt=109]",
      "2 "
      "[115:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "42e01f]",
      "2 [116:video/rtx/90000/0;apt=115]",
      "2 "
      "[117:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "4d001f]",
      "2 [118:video/rtx/90000/0;apt=117]",
      "2 "
      "[39:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "4d001f]",
      "2 [40:video/rtx/90000/0;apt=39]",
      "2 [45:video/AV1/90000/0;level-idx=5;profile=0;tier=0]",
      "2 [46:video/rtx/90000/0;apt=45]",
      "2 [98:video/VP9/90000/0;profile-id=0]",
      "2 [99:video/rtx/90000/0;apt=98]",
      "2 [100:video/VP9/90000/0;profile-id=2]",
      "2 [101:video/rtx/90000/0;apt=100]",
      "2 [119:video/red/90000/0]",
      "2 [120:video/rtx/90000/0;apt=119]",
      "2 [121:video/ulpfec/90000/0]"};
  EXPECT_THAT(CodecList(*callee()->pc()->local_description()),
              ElementsAreArray(callee_local));
  std::vector<std::string> callee_remote = {
      "1 [111:audio/opus/48000/2;minptime=10;useinbandfec=1]",
      "1 [63:audio/red/48000/2;=111/111]",
      "1 [9:audio/G722/8000/1]",
      "1 [0:audio/PCMU/8000/1]",
      "1 [8:audio/PCMA/8000/1]",
      "1 [13:audio/CN/8000/1]",
      "1 [110:audio/telephone-event/48000/1]",
      "1 [126:audio/telephone-event/8000/1]",
      "2 [96:video/VP8/90000/0]",
      "2 [97:video/rtx/90000/0;apt=96]",
      "2 "
      "[103:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "42001f]",
      "2 [104:video/rtx/90000/0;apt=103]",
      "2 "
      "[107:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "42001f]",
      "2 [108:video/rtx/90000/0;apt=107]",
      "2 "
      "[109:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "42e01f]",
      "2 [114:video/rtx/90000/0;apt=109]",
      "2 "
      "[115:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "42e01f]",
      "2 [116:video/rtx/90000/0;apt=115]",
      "2 "
      "[117:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=1;profile-level-id="
      "4d001f]",
      "2 [118:video/rtx/90000/0;apt=117]",
      "2 "
      "[39:video/H264/90000/"
      "0;level-asymmetry-allowed=1;packetization-mode=0;profile-level-id="
      "4d001f]",
      "2 [40:video/rtx/90000/0;apt=39]",
      "2 [45:video/AV1/90000/0;level-idx=5;profile=0;tier=0]",
      "2 [46:video/rtx/90000/0;apt=45]",
      "2 [98:video/VP9/90000/0;profile-id=0]",
      "2 [99:video/rtx/90000/0;apt=98]",
      "2 [100:video/VP9/90000/0;profile-id=2]",
      "2 [101:video/rtx/90000/0;apt=100]",
      "2 [119:video/red/90000/0]",
      "2 [120:video/rtx/90000/0;apt=119]",
      "2 [121:video/ulpfec/90000/0]"};
  EXPECT_THAT(CodecList(*callee()->pc()->remote_description()),
              ElementsAreArray(callee_local));
}

}  // namespace
}  // namespace webrtc
