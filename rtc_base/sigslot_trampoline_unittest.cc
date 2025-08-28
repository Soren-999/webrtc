/*
 *  Copyright 2025 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_base/sigslot_trampoline.h"

#include <utility>

#include "absl/functional/any_invocable.h"
#include "rtc_base/third_party/sigslot/sigslot.h"
#include "test/gtest.h"

namespace webrtc {
class ClassWithSlots {
 public:
  ClassWithSlots() : signal_0_trampoline_(this), signal_1_trampoline_(this) {}

  sigslot::signal0<> Signal0;
  void NotifySignal0() { Signal0(); }
  void SubscribeSignal0(absl::AnyInvocable<void()> callback) {
    signal_0_trampoline_.Subscribe(std::move(callback));
  }
  sigslot::signal1<int> Signal1;
  void NotifySignal1(int arg) { Signal1(arg); }
  void SubscribeSignal1(absl::AnyInvocable<void(int)> callback) {
    signal_1_trampoline_.Subscribe(std::move(callback));
  }

 private:
  SignalTrampoline<ClassWithSlots, &ClassWithSlots::Signal0>
      signal_0_trampoline_;
  SignalTrampoline<ClassWithSlots, &ClassWithSlots::Signal1>
      signal_1_trampoline_;
};

TEST(SigslotTrampolineTest, FireSignal0) {
  ClassWithSlots item;
  bool called = false;
  item.SubscribeSignal0([&] { called = true; });
  ASSERT_FALSE(called);
  item.NotifySignal0();
  ASSERT_TRUE(called);
}

TEST(SigslotTrampolineTest, FireSignal1) {
  ClassWithSlots item;
  bool called = false;
  int arg_seen = 0;
  item.SubscribeSignal1([&](int arg) {
    called = true;
    arg_seen = arg;
  });
  ASSERT_FALSE(called);
  item.NotifySignal1(7);
  ASSERT_TRUE(called);
  ASSERT_EQ(arg_seen, 7);
}

}  // namespace webrtc
