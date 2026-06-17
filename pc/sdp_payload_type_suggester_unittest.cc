/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "pc/sdp_payload_type_suggester.h"

#include <memory>
#include <string>
#include <utility>

#include "absl/strings/string_view.h"
#include "api/jsep.h"
#include "api/payload_type.h"
#include "api/peer_connection_interface.h"
#include "api/rtc_error.h"
#include "media/base/codec.h"
#include "media/base/media_constants.h"
#include "pc/session_description.h"
#include "test/create_test_environment.h"
#include "test/gtest.h"

namespace webrtc {

namespace {

constexpr absl::string_view kAudioMid1 = "a1";

const PeerConnectionInterface::BundlePolicy kBundlePolicy =
    PeerConnectionInterface::kBundlePolicyMaxBundle;

class SdpPayloadTypeSuggesterTest : public testing::Test {
 public:
  void AddAudioSection(SessionDescription* description) {
    std::unique_ptr<AudioContentDescription> audio =
        std::make_unique<AudioContentDescription>();
    audio->set_rtcp_mux(true);
    description->AddContent(std::string(kAudioMid1), MediaProtocolType::kRtp,
                            /* rejected= */ false, std::move(audio));
  }

 protected:
  SdpPayloadTypeSuggester suggester_{kBundlePolicy, CreateTestEnvironment()};
};

TEST_F(SdpPayloadTypeSuggesterTest, SuggestPayloadTypeBasic) {
  Codec pcmu_codec =
      CreateAudioCodec(PayloadType::NotSet(), kPcmuCodecName, 8000, 1);
  RTCErrorOr<PayloadType> pcmu_pt =
      suggester_.SuggestPayloadType("mid", pcmu_codec);
  ASSERT_TRUE(pcmu_pt.ok());
  EXPECT_EQ(pcmu_pt.value(), PayloadType(0));
}

TEST_F(SdpPayloadTypeSuggesterTest, SuggestPayloadTypeReusesRemotePayloadType) {
  const PayloadType remote_lyra_pt(99);
  Codec remote_lyra_codec = CreateAudioCodec(remote_lyra_pt, "lyra", 8000, 1);
  std::unique_ptr<SessionDescription> offer =
      std::make_unique<SessionDescription>();
  AddAudioSection(offer.get());
  offer->contents()[0].media_description()->set_codecs({remote_lyra_codec});
  EXPECT_TRUE(
      suggester_.Update(offer.get(), /* local= */ false, SdpType::kOffer).ok());
  Codec local_lyra_codec =
      CreateAudioCodec(PayloadType::NotSet(), "lyra", 8000, 1);
  RTCErrorOr<PayloadType> lyra_pt =
      suggester_.SuggestPayloadType(kAudioMid1, local_lyra_codec);
  ASSERT_TRUE(lyra_pt.ok());
  EXPECT_EQ(lyra_pt.value(), remote_lyra_pt);
}

TEST_F(SdpPayloadTypeSuggesterTest,
       SuggestPayloadTypeAvoidsRemoteLocalConflict) {
  // libwebrtc will normally allocate 110 to DTMF/48000
  const PayloadType remote_opus_pt(110);
  Codec remote_opus_codec = CreateAudioCodec(remote_opus_pt, "opus", 48000, 2);
  std::unique_ptr<SessionDescription> offer =
      std::make_unique<SessionDescription>();
  AddAudioSection(offer.get());
  offer->contents()[0].media_description()->set_codecs({remote_opus_codec});
  EXPECT_TRUE(
      suggester_.Update(offer.get(), /* local= */ false, SdpType::kOffer).ok());
  // Check that we get the Opus codec back with the remote PT
  Codec local_opus_codec =
      CreateAudioCodec(PayloadType::NotSet(), "opus", 48000, 2);
  RTCErrorOr<PayloadType> local_opus_pt =
      suggester_.SuggestPayloadType(kAudioMid1, local_opus_codec);
  EXPECT_EQ(local_opus_pt.value(), remote_opus_pt);
  // Check that we don't get 110 allocated for DTMF, since it's in use for opus
  Codec local_other_codec =
      CreateAudioCodec(PayloadType::NotSet(), kDtmfCodecName, 48000, 1);
  RTCErrorOr<PayloadType> other_pt =
      suggester_.SuggestPayloadType(kAudioMid1, local_other_codec);
  ASSERT_TRUE(other_pt.ok());
  EXPECT_NE(other_pt.value(), remote_opus_pt);
}

// Reproduces the BUNDLE codec collision (sdp_offer_answer.cc) that happens when
// an m= section being added to an already-established BUNDLE group is allowed
// to reuse a payload type that the group has bound to a different codec. While
// an offer is being generated the new section is not yet part of the committed
// grouping, so the suggester is told about it through the proposed grouping.
TEST_F(SdpPayloadTypeSuggesterTest,
       ProposedBundleGroupPreventsPayloadTypeCollision) {
  // During the original offer the established section "v0" advertised VP8 on
  // PT 103, so the picker learns that 103 can map to VP8.
  Codec vp8 = CreateVideoCodec(PayloadType(103), kVp8CodecName);
  ASSERT_TRUE(suggester_.AddLocalMapping("v0", PayloadType(103), vp8).ok());
  // A later renegotiation rebinds PT 103 on "v0" to a different codec (VP9).
  Codec vp9 = CreateVideoCodec(PayloadType(103), kVp9CodecName);
  ASSERT_TRUE(suggester_.AddLocalMapping("v0", PayloadType(103), vp9).ok());

  // A new section "v1" is being added to the same BUNDLE group as "v0". Because
  // the offer is still being generated, this grouping is only visible through
  // the proposed bundle groups.
  suggester_.SetProposedBundleGroups({{"v0", "v1"}});

  // Suggesting VP8 for "v1" must not reuse PT 103: it is bound to VP9 on "v0"
  // and both sections share one payload type space within the BUNDLE group.
  Codec vp8_query = CreateVideoCodec(PayloadType::NotSet(), kVp8CodecName);
  RTCErrorOr<PayloadType> pt = suggester_.SuggestPayloadType("v1", vp8_query);
  ASSERT_TRUE(pt.ok());
  EXPECT_NE(pt.value(), PayloadType(103));
}

// Once offer/answer generation finishes the proposed grouping is cleared by
// passing an empty list; after that an unrelated, uncommitted mid keeps its own
// payload type space again.
TEST_F(SdpPayloadTypeSuggesterTest,
       ClearingProposedBundleGroupsRestoresIndependentMids) {
  Codec vp8 = CreateVideoCodec(PayloadType(103), kVp8CodecName);
  ASSERT_TRUE(suggester_.AddLocalMapping("v0", PayloadType(103), vp8).ok());

  // "v1" is grouped with "v0" while the offer is generated, then cleared.
  suggester_.SetProposedBundleGroups({{"v0", "v1"}});
  suggester_.SetProposedBundleGroups({});

  // With no proposed grouping and nothing committed, "v1" has its own payload
  // type space and may reuse PT 103 for VP8.
  Codec vp8_query = CreateVideoCodec(PayloadType::NotSet(), kVp8CodecName);
  RTCErrorOr<PayloadType> pt = suggester_.SuggestPayloadType("v1", vp8_query);
  ASSERT_TRUE(pt.ok());
  EXPECT_EQ(pt.value(), PayloadType(103));
}

}  // namespace
}  // namespace webrtc
