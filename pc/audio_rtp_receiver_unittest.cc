/*
 *  Copyright 2021 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "pc/audio_rtp_receiver.h"

#include <atomic>
#include <cstdint>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "api/make_ref_counted.h"
#include "api/scoped_refptr.h"
#include "api/test/rtc_error_matchers.h"
#include "api/units/time_delta.h"
#include "media/base/media_channel.h"
#include "pc/test/mock_voice_media_receive_channel_interface.h"
#include "rtc_base/thread.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/run_loop.h"
#include "test/time_controller/simulated_time_controller.h"
#include "test/wait_until.h"

using ::testing::_;
using ::testing::Eq;
using ::testing::InvokeWithoutArgs;
using ::testing::IsNull;
using ::testing::NotNull;

static const int kTimeOut = 100;
static const double kDefaultVolume = 1;
static const double kVolume = 3.7;
static const double kVolumeMuted = 0.0;
static const uint32_t kSsrc = 3;

namespace webrtc {
class AudioRtpReceiverTest : public ::testing::Test {
 protected:
  AudioRtpReceiverTest()
      : worker_thread_(Thread::Create()),
        receiver_(make_ref_counted<AudioRtpReceiver>(
            worker_thread_.get(),
            std::string(),
            std::vector<std::string>(),
            /*enable_sframe_at_owner=*/nullptr)) {
    worker_thread_->Start();
    EXPECT_CALL(receive_channel_, SetRawAudioSink(kSsrc, NotNull()));
    EXPECT_CALL(receive_channel_, SetRawAudioSink(kSsrc, IsNull()));
    EXPECT_CALL(receive_channel_, SetBaseMinimumPlayoutDelayMs(kSsrc, _));
  }

  ~AudioRtpReceiverTest() override {
    EXPECT_CALL(receive_channel_, SetOutputVolume(kSsrc, kVolumeMuted));
    SetMediaChannel(nullptr);
  }

  void SetMediaChannel(MediaReceiveChannelInterface* media_channel) {
    worker_thread_->BlockingCall(
        [&]() { receiver_->SetMediaChannel(media_channel); });
  }

  test::RunLoop loop_;
  std::unique_ptr<Thread> worker_thread_;
  scoped_refptr<AudioRtpReceiver> receiver_;
  MockVoiceMediaReceiveChannelInterface receive_channel_;
};

TEST_F(AudioRtpReceiverTest, SetOutputVolumeIsCalled) {
  std::atomic_int set_volume_calls(0);

  EXPECT_CALL(receive_channel_, SetOutputVolume(kSsrc, kDefaultVolume))
      .WillOnce(InvokeWithoutArgs([&] {
        set_volume_calls++;
        return true;
      }));

  receiver_->track();
  receiver_->track()->set_enabled(true);
  SetMediaChannel(&receive_channel_);
  EXPECT_CALL(receive_channel_, SetDefaultRawAudioSink(_)).Times(0);
  auto setup_task = receiver_->GetSetupForMediaChannel(kSsrc);
  worker_thread_->BlockingCall([&]() { std::move(setup_task)(); });

  EXPECT_CALL(receive_channel_, SetOutputVolume(kSsrc, kVolume))
      .WillOnce(InvokeWithoutArgs([&] {
        set_volume_calls++;
        return true;
      }));

  receiver_->OnSetVolume(kVolume);
  EXPECT_THAT(WaitUntil([&] { return set_volume_calls.load(); }, Eq(2),
                        {.timeout = TimeDelta::Millis(kTimeOut)}),
              IsRtcOk());
}

TEST_F(AudioRtpReceiverTest, VolumesSetBeforeStartingAreRespected) {
  // Set the volume before setting the media channel. It should still be used
  // as the initial volume.
  receiver_->OnSetVolume(kVolume);

  receiver_->track()->set_enabled(true);
  SetMediaChannel(&receive_channel_);

  // The previosly set initial volume should be propagated to the provided
  // media_channel_ as soon as GetSetupForMediaChannel is called.
  EXPECT_CALL(receive_channel_, SetOutputVolume(kSsrc, kVolume));

  auto setup_task = receiver_->GetSetupForMediaChannel(kSsrc);
  worker_thread_->BlockingCall([&]() { std::move(setup_task)(); });
}

// Tests that OnChanged notifications are processed correctly on the worker
// thread when a media channel pointer is passed to the receiver via the
// constructor.
TEST(AudioRtpReceiver, OnChangedNotificationsAfterConstruction) {
  test::RunLoop loop;

  std::unique_ptr<Thread> worker_thread = Thread::Create();
  worker_thread->Start();
  MockVoiceMediaReceiveChannelInterface receive_channel;
  auto receiver = make_ref_counted<AudioRtpReceiver>(
      worker_thread.get(), std::string(), std::vector<std::string>(),
      /*enable_sframe_at_owner=*/nullptr, &receive_channel);

  EXPECT_CALL(receive_channel, SetDefaultRawAudioSink(IsNull())).Times(1);
  EXPECT_CALL(receive_channel, SetDefaultRawAudioSink(NotNull())).Times(1);
  EXPECT_CALL(receive_channel, SetDefaultOutputVolume(kDefaultVolume)).Times(1);
  auto setup_task = receiver->GetSetupForUnsignaledMediaChannel();
  worker_thread->BlockingCall([&]() { std::move(setup_task)(); });

  // When the track is marked as disabled, an async notification is queued
  // for the worker thread. This notification should trigger the volume
  // of the media channel to be set to kVolumeMuted.
  // Set the expectation first for the call, before changing the track state.
  EXPECT_CALL(receive_channel, SetDefaultOutputVolume(kVolumeMuted)).Times(1);

  // Mark the track as disabled.
  receiver->track()->set_enabled(false);

  // Flush the worker thread.
  worker_thread->BlockingCall([] {});

  EXPECT_CALL(receive_channel, SetDefaultOutputVolume(kVolumeMuted)).Times(1);
  worker_thread->BlockingCall([&]() { receiver->SetMediaChannel(nullptr); });
}

TEST(AudioRtpReceiver, SourceStateMutedWhenNoPacketsArrive) {
  // Start the clock close to max uint32_t and run the tests twice, once before
  // wrap-around and once with wrap-around considered.
  webrtc::GlobalSimulatedTimeController time_controller(
      Timestamp::Millis(std::numeric_limits<uint32_t>::max() - 2000));
  MockVoiceMediaReceiveChannelInterface media_channel;
  auto receiver = make_ref_counted<AudioRtpReceiver>(
      time_controller.GetMainThread(), std::string(),
      std::vector<std::string>(), /*enable_sframe_at_owner=*/nullptr,
      &media_channel);

  constexpr uint32_t kSsrc = 123;

  EXPECT_CALL(media_channel, SetBaseMinimumPlayoutDelayMs(kSsrc, _));
  EXPECT_CALL(media_channel, SetRawAudioSink(kSsrc, IsNull())).Times(1);
  EXPECT_CALL(media_channel, SetRawAudioSink(kSsrc, NotNull())).Times(1);
  EXPECT_CALL(media_channel, SetOutputVolume(kSsrc, _)).Times(1);

  // Grab the callback object.
  absl::AnyInvocable<void(uint32_t, std::optional<uint8_t>)> level_callback;
  EXPECT_CALL(media_channel,
              SetAudioLevelCallback(std::optional<uint32_t>(kSsrc), _))
      .WillRepeatedly(
          [&](std::optional<uint32_t> ssrc,
              absl::AnyInvocable<void(uint32_t, std::optional<uint8_t>)> cb) {
            level_callback = std::move(cb);
          });
  auto setup_task = receiver->GetSetupForMediaChannel(kSsrc);
  time_controller.GetMainThread()->BlockingCall(
      [&]() { std::move(setup_task)(); });
  ASSERT_TRUE(level_callback);

  auto track = receiver->audio_track();
  EXPECT_TRUE(track->enabled());
  EXPECT_EQ(track->state(), AudioTrackInterface::kLive);
  auto* source = track->GetSource();

  // Mock class to verify that we get state change notifications from the track
  // whenever the source state changes.
  class MockObserver : public ObserverInterface {
   public:
    MOCK_METHOD(void, OnChanged, (), (override));
  } observer;

  track->RegisterObserver(&observer);

  for (int i = 0; i < 2; ++i) {
    // Simulate the first audio packet arriving.
    level_callback(time_controller.GetClock()->CurrentTime().ms(), 30);
    EXPECT_EQ(source->state(), AudioSourceInterface::kLive);
    EXPECT_CALL(observer, OnChanged()).Times(0);
    time_controller.AdvanceTime(TimeDelta::Millis(20));

    // Now simulate no packets arriving. Passing `std::nullopt` is what
    // SourceTracker will do when no packets have arrived from a remote source
    // based on a timeout interval. See `SourceTracker::kTimeout`.
    // The state of the source should transition to `kMuted`.
    const auto muted_timestamp = time_controller.GetClock()->CurrentTime();
    level_callback(muted_timestamp.ms(), std::nullopt);
    EXPECT_CALL(observer, OnChanged()).Times(1);
    time_controller.AdvanceTime(TimeDelta::Millis(20));
    EXPECT_EQ(source->state(), AudioSourceInterface::kMuted);
    testing::Mock::VerifyAndClearExpectations(&observer);

    // Wake up the track again with a valid audio packet again.
    const auto wakeup_timestamp = time_controller.GetClock()->CurrentTime();
    level_callback(wakeup_timestamp.ms(), 50);
    EXPECT_CALL(observer, OnChanged()).Times(1);
    time_controller.AdvanceTime(TimeDelta::Millis(20));
    EXPECT_EQ(source->state(), AudioSourceInterface::kLive);
    testing::Mock::VerifyAndClearExpectations(&observer);

    // Deliver an out-of-order 'muted' packet, pretend that we're back at the
    // `muted_timestamp` point in time. This callback should now be ignored and
    // the state should remain `kLive`.
    level_callback(muted_timestamp.ms(), std::nullopt);
    EXPECT_CALL(observer, OnChanged()).Times(0);
    time_controller.AdvanceTime(TimeDelta::Millis(20));
    EXPECT_EQ(source->state(), AudioSourceInterface::kLive);
    testing::Mock::VerifyAndClearExpectations(&observer);

    if (i == 0) {
      // Skip a bit into the future, close to the point of max uint32_t
      // (max-25ms), and do the same thing again. This time, the timestamp
      // passed to the callback function, will wrap-around.
      auto now = time_controller.GetClock()->CurrentTime();
      time_controller.AdvanceTime(TimeDelta::Millis(
          std::numeric_limits<uint32_t>::max() - now.ms() - 25));
    }
  }

  track->UnregisterObserver(&observer);

  EXPECT_CALL(media_channel, SetOutputVolume(kSsrc, kVolumeMuted));
  receiver->SetMediaChannel(nullptr);
  ASSERT_FALSE(level_callback);
}

}  // namespace webrtc
