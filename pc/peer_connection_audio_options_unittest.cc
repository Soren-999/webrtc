/*
 *  Copyright 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/audio_codecs/builtin_audio_decoder_factory.h"
#include "api/audio_codecs/builtin_audio_encoder_factory.h"
#include "api/audio_options.h"
#include "api/create_peerconnection_factory.h"
#include "api/jsep.h"
#include "api/make_ref_counted.h"
#include "api/media_types.h"
#include "api/peer_connection_interface.h"
#include "api/rtc_error.h"
#include "api/rtp_transceiver_direction.h"
#include "api/rtp_transceiver_interface.h"
#include "api/scoped_refptr.h"
#include "media/engine/webrtc_voice_engine.h"
#include "modules/audio_device/include/mock_audio_device.h"
#include "pc/channel_interface.h"
#include "pc/rtp_transceiver.h"
#include "pc/test/mock_peer_connection_observers.h"
#include "rtc_base/logging.h"
#include "test/gtest.h"
#include "test/run_loop.h"

namespace webrtc {

// Helper observers that quit the run loop.
class QuitOnSuccessCreateObserver
    : public MockCreateSessionDescriptionObserver {
 public:
  explicit QuitOnSuccessCreateObserver(test::RunLoop* loop) : loop_(loop) {}
  void OnSuccess(SessionDescriptionInterface* desc) override {
    MockCreateSessionDescriptionObserver::OnSuccess(desc);
    loop_->Quit();
  }
  void OnFailure(RTCError error) override {
    MockCreateSessionDescriptionObserver::OnFailure(error);
    loop_->Quit();
  }

 private:
  test::RunLoop* loop_;
};

class QuitOnSuccessSetObserver : public MockSetSessionDescriptionObserver {
 public:
  explicit QuitOnSuccessSetObserver(test::RunLoop* loop) : loop_(loop) {}
  static scoped_refptr<QuitOnSuccessSetObserver> Create(test::RunLoop* loop) {
    return make_ref_counted<QuitOnSuccessSetObserver>(loop);
  }
  void OnSuccess() override {
    MockSetSessionDescriptionObserver::OnSuccess();
    loop_->Quit();
  }
  void OnFailure(RTCError error) override {
    MockSetSessionDescriptionObserver::OnFailure(error);
    loop_->Quit();
  }

 private:
  test::RunLoop* loop_;
};

class AudioOptionsPropagationTest : public ::testing::Test {
 protected:
  AudioOptionsPropagationTest()
      : run_loop_(),
        pc_factory_(CreatePeerConnectionFactory(
            nullptr,
            nullptr,
            nullptr,
            test::MockAudioDeviceModule::CreateNice(),
            CreateBuiltinAudioEncoderFactory(),
            CreateBuiltinAudioDecoderFactory(),
            nullptr,
            nullptr,
            nullptr,
            nullptr)) {}

  test::RunLoop run_loop_;
  scoped_refptr<PeerConnectionFactoryInterface> pc_factory_;
};

TEST_F(AudioOptionsPropagationTest,
       AudioOptionsNotPropagatedToInternalChannel) {
  PeerConnectionInterface::RTCConfiguration config;
  config.sdp_semantics = SdpSemantics::kUnifiedPlan;

  // Create PeerConnection
  MockPeerConnectionObserver observer;
  auto result = pc_factory_->CreatePeerConnectionOrError(
      config, PeerConnectionDependencies(&observer));
  if (!result.ok()) {
    RTC_LOG(LS_ERROR) << "CreatePeerConnection failed: "
                      << result.error().message();
  }
  ASSERT_TRUE(result.ok());
  auto pc = result.MoveValue();
  observer.SetPeerConnectionInterface(pc.get());

  // Add Transceiver (Audio)
  RtpTransceiverInit init;
  init.direction = RtpTransceiverDirection::kSendRecv;
  auto transceiver_or_error = pc->AddTransceiver(MediaType::AUDIO, init);
  ASSERT_TRUE(transceiver_or_error.ok());
  auto transceiver = transceiver_or_error.MoveValue();
  auto proxy = static_cast<RtpTransceiverProxy*>(transceiver.get());
  auto* internal_transceiver = static_cast<RtpTransceiver*>(proxy->internal());

  // Negotiate to create the channel
  auto create_observer =
      make_ref_counted<QuitOnSuccessCreateObserver>(&run_loop_);
  pc->CreateOffer(create_observer.get(),
                  PeerConnectionInterface::RTCOfferAnswerOptions());

  // Wait for offer
  run_loop_.Run();
  EXPECT_TRUE(create_observer->called());
  auto offer = create_observer->MoveDescription();

  auto set_observer = QuitOnSuccessSetObserver::Create(&run_loop_);
  pc->SetLocalDescription(set_observer.get(), offer.release());
  run_loop_.Run();
  EXPECT_TRUE(set_observer->called());
  EXPECT_TRUE(set_observer->result());

  // VERIFY: channel() should now be set on the internal transceiver
  EXPECT_NE(internal_transceiver->channel(), nullptr);

  auto* voice_channel_interface =
      internal_transceiver->channel()->voice_media_receive_channel();
  ASSERT_NE(voice_channel_interface, nullptr);
  auto* voice_channel =
      static_cast<WebRtcVoiceReceiveChannel*>(voice_channel_interface);

  // Initial check: options should be default (200)
  AudioOptions opts = voice_channel->options();
  EXPECT_EQ(opts.audio_jitter_buffer_max_packets, 200);

  // Act: Update Configuration with specific jitter buffer settings
  PeerConnectionInterface::RTCConfiguration new_config = pc->GetConfiguration();
  new_config.audio_jitter_buffer_max_packets = 50;
  new_config.audio_jitter_buffer_min_delay_ms = 123;

  ASSERT_TRUE(pc->SetConfiguration(new_config).ok());

  // Assert: Failure to propagate means values remain 0 (or 200)
  opts = voice_channel->options();
  EXPECT_EQ(opts.audio_jitter_buffer_max_packets, 50);
  EXPECT_EQ(opts.audio_jitter_buffer_min_delay_ms, 123);
}

}  // namespace webrtc
