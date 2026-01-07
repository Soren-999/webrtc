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
#include <utility>
#include <vector>

#include "api/audio_options.h"
#include "api/create_modular_peer_connection_factory.h"
#include "api/jsep.h"
#include "api/make_ref_counted.h"
#include "api/media_types.h"
#include "api/peer_connection_interface.h"
#include "api/rtc_error.h"
#include "api/scoped_refptr.h"
#include "media/base/fake_media_engine.h"
#include "pc/peer_connection.h"
#include "pc/peer_connection_proxy.h"
#include "pc/rtp_transceiver.h"
#include "pc/test/enable_fake_media.h"
#include "pc/test/mock_peer_connection_observers.h"
#include "rtc_base/thread.h"
#include "test/gtest.h"
#include "test/run_loop.h"

namespace webrtc {
namespace {

using test::RunLoop;

// Helper observers that quit the run loop.
class QuitOnSuccessCreateObserver
    : public MockCreateSessionDescriptionObserver {
 public:
  explicit QuitOnSuccessCreateObserver(RunLoop& loop) : loop_(loop) {}
  void OnSuccess(SessionDescriptionInterface* desc) override {
    MockCreateSessionDescriptionObserver::OnSuccess(desc);
    loop_.Quit();
  }
  void OnFailure(RTCError error) override {
    MockCreateSessionDescriptionObserver::OnFailure(error);
    loop_.Quit();
  }

 private:
  RunLoop& loop_;
};

class QuitOnSuccessSetObserver : public MockSetSessionDescriptionObserver {
 public:
  explicit QuitOnSuccessSetObserver(RunLoop& loop) : loop_(loop) {}
  static scoped_refptr<QuitOnSuccessSetObserver> Create(RunLoop& loop) {
    return make_ref_counted<QuitOnSuccessSetObserver>(loop);
  }
  void OnSuccess() override {
    MockSetSessionDescriptionObserver::OnSuccess();
    loop_.Quit();
  }
  void OnFailure(RTCError error) override {
    MockSetSessionDescriptionObserver::OnFailure(error);
    loop_.Quit();
  }

 private:
  RunLoop& loop_;
};

}  // namespace

class AudioOptionsTestFixture {
 public:
  AudioOptionsTestFixture()
      : worker_thread_(Thread::Create()),
        network_thread_(Thread::CreateWithSocketServer()) {
    network_thread_->Start();
    worker_thread_->Start();

    PeerConnectionFactoryDependencies dependencies;
    dependencies.network_thread = network_thread_.get();
    dependencies.worker_thread = worker_thread_.get();
    dependencies.signaling_thread = Thread::Current();

    EnableFakeMedia(dependencies, std::make_unique<FakeMediaEngine>());

    pc_factory_ = CreateModularPeerConnectionFactory(std::move(dependencies));
  }

  std::unique_ptr<Thread> worker_thread_;
  std::unique_ptr<Thread> network_thread_;
  scoped_refptr<PeerConnectionFactoryInterface> pc_factory_;
  scoped_refptr<PeerConnectionInterface> pc_;
  MockPeerConnectionObserver observer_;
};

TEST(PeerConnectionAudioOptionsTest, AudioOptionsAppliedOnCreateChannel) {
  RunLoop loop;
  AudioOptionsTestFixture fixture;

  PeerConnectionInterface::RTCConfiguration config;
  // Set specific audio jitter buffer options in the configuration.
  config.audio_jitter_buffer_max_packets = 123;
  config.audio_jitter_buffer_fast_accelerate = true;

  auto result = fixture.pc_factory_->CreatePeerConnectionOrError(
      config, PeerConnectionDependencies(&fixture.observer_));
  ASSERT_TRUE(result.ok());
  fixture.pc_ = result.MoveValue();
  auto* pc = fixture.pc_.get();
  fixture.observer_.SetPeerConnectionInterface(pc);

  // Add an audio transceiver.
  auto transceiver_result = pc->AddTransceiver(MediaType::AUDIO);
  ASSERT_TRUE(transceiver_result.ok());

  // Create offer and set local description to trigger CreateChannel.
  auto offer_observer = make_ref_counted<QuitOnSuccessCreateObserver>(loop);
  pc->CreateOffer(offer_observer.get(),
                  PeerConnectionInterface::RTCOfferAnswerOptions());
  loop.Run();
  EXPECT_TRUE(offer_observer->called());
  std::unique_ptr<SessionDescriptionInterface> offer =
      offer_observer->MoveDescription();

  scoped_refptr<QuitOnSuccessSetObserver> sld_observer =
      QuitOnSuccessSetObserver::Create(loop);
  pc->SetLocalDescription(sld_observer.get(), offer.release());
  loop.Run();
  EXPECT_TRUE(sld_observer->called());

  // Verify that the options were applied to the voice media channel.
  // We need to unwrap the proxies to access the internal MediaChannel.
  // This is done on the current thread (signaling thread).
  auto* pc_proxy =
      static_cast<PeerConnectionProxyWithInternal<PeerConnectionInterface>*>(
          pc);
  auto* pc_impl = static_cast<PeerConnection*>(pc_proxy->internal());

  auto transceivers = pc_impl->GetTransceiversInternal();
  ASSERT_EQ(transceivers.size(), 1u);

  auto* transceiver_impl = transceivers[0]->internal();
  ASSERT_TRUE(transceiver_impl->channel());

  auto* media_channel = transceiver_impl->channel()->media_receive_channel();
  ASSERT_TRUE(media_channel);

  auto* fake_voice_channel =
      static_cast<FakeVoiceMediaReceiveChannel*>(media_channel);

  // Check if options were applied.
  // Note: FakeVoiceMediaReceiveChannel::options() returns AudioOptions.
  EXPECT_EQ(fake_voice_channel->options().audio_jitter_buffer_max_packets, 123);
  EXPECT_EQ(fake_voice_channel->options().audio_jitter_buffer_fast_accelerate,
            true);
}
}  // namespace webrtc
