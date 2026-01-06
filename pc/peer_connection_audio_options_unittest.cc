/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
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
#include "api/create_peerconnection_factory.h"
#include "api/peer_connection_interface.h"
#include "media/base/fake_media_engine.h"
#include "pc/peer_connection.h"
#include "pc/peer_connection_proxy.h"
#include "pc/rtp_transceiver.h"
#include "pc/test/enable_fake_media.h" 
#include "pc/test/mock_peer_connection_observers.h" 
#include "api/make_ref_counted.h"
#include "rtc_base/thread.h"
#include "test/gtest.h"

using ::webrtc::FakeMediaEngine;
using ::webrtc::PeerConnectionDependencies;
using ::webrtc::PeerConnectionFactoryInterface;
using ::webrtc::PeerConnectionInterface;
using ::webrtc::PeerConnectionProxyWithInternal;
using ::webrtc::MediaType;
using ::webrtc::PeerConnection;
using ::webrtc::FakeVoiceMediaReceiveChannel;

#include "rtc_base/time_utils.h"

namespace webrtc {

bool Wait(std::function<bool()> check, int timeout_ms) {
    int64_t start = TimeMillis();
    while (!check() && TimeMillis() - start < timeout_ms) {
      if (Thread::Current()) {
        Thread::Current()->ProcessMessages(10);
      } else {
// Fallback if no thread is attached (shouldn't happen in this test fixture,
        // but safe). Actually, we need to sleep if we can't process messages.
        // But since we are in a test with threads, let's just make sure we
        // don't crash. For this test, we are on the main thread which might not
        // be wrapped as rtc::Thread by the fixture's internal threads, but
        // GTest usually runs on a thread that isn't automatically an rtc::Thread
        // unless we wrap it or use Scoped. Let's use 10ms sleep if no thread
        // current.
        Thread::SleepMs(10);
      }
    }
    return check();
}

class AudioOptionsTestFixture {
 public:
  AudioOptionsTestFixture()
      : network_thread_(Thread::CreateWithSocketServer()),
        worker_thread_(Thread::Create()),
        signaling_thread_(Thread::Create()) {
    network_thread_->Start();
    worker_thread_->Start();
    signaling_thread_->Start();
  }

  void SetUp() {
    PeerConnectionFactoryDependencies dependencies;
    dependencies.network_thread = network_thread_.get();
    dependencies.worker_thread = worker_thread_.get();
    dependencies.signaling_thread = signaling_thread_.get();

    EnableFakeMedia(dependencies, std::make_unique<FakeMediaEngine>());

    pc_factory_ = CreateModularPeerConnectionFactory(std::move(dependencies));
  }

  std::unique_ptr<Thread> network_thread_;
  std::unique_ptr<Thread> worker_thread_;
  std::unique_ptr<Thread> signaling_thread_;
  scoped_refptr<PeerConnectionFactoryInterface> pc_factory_;
  scoped_refptr<PeerConnectionInterface> pc_;
  webrtc::MockPeerConnectionObserver observer_;
};

TEST(PeerConnectionAudioOptionsTest, AudioOptionsAppliedOnCreateChannel) {
  AudioOptionsTestFixture fixture;
  fixture.SetUp();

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
  auto transceiver = transceiver_result.MoveValue();

  // Create offer and set local description to trigger CreateChannel.
  auto offer_observer =
      make_ref_counted<webrtc::MockCreateSessionDescriptionObserver>();
  pc->CreateOffer(offer_observer.get(),
                  webrtc::PeerConnectionInterface::RTCOfferAnswerOptions());
  EXPECT_TRUE(Wait([&] { return offer_observer->called(); }, 5000));
  auto offer = offer_observer->MoveDescription();

  auto sld_observer =
      make_ref_counted<webrtc::MockSetSessionDescriptionObserver>();
  pc->SetLocalDescription(sld_observer.get(), offer.release());
  EXPECT_TRUE(Wait([&] { return sld_observer->called(); }, 5000));

  // Verify that the options were applied to the voice media channel.
  // We need to unwrap the proxies to access the internal MediaChannel.
  // This must be done on the signaling thread.
  fixture.signaling_thread_->BlockingCall([&] {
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
    EXPECT_EQ(fake_voice_channel->options().audio_jitter_buffer_max_packets,
              123);
    EXPECT_EQ(fake_voice_channel->options().audio_jitter_buffer_fast_accelerate,
              true);
  });
}
}  // namespace webrtc
