/*
 *  Copyright 2025 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef RTC_BASE_SIGSLOT_TRAMPOLINE_H_
#define RTC_BASE_SIGSLOT_TRAMPOLINE_H_

#include <utility>

#include "absl/functional/any_invocable.h"
#include "rtc_base/callback_list.h"
#include "rtc_base/third_party/sigslot/sigslot.h"

namespace webrtc {
// A template to simplify the replacement of sigslot::Signal with a
// CallbackList.

// THIS IS A TEMPORARY OBJECT:
// Once all callers have converted to Subscribe* and Notify*, the signal
// and the trampoline can be replaced with a CallbackList, or, for the case
// where only one listener can ever exist, a simple callback.

// Usage, for class MyClass and signal SignalMyNamedEvent:
// class MyClass {
//   MyClass()
//     : my_named_event_trampoline_(this) {}
//   // existing:
//   sigslot::signal0<> SignalMyNamedEvent;
//   // new, this is what we want callers to use instead
//   void NotifyMyNamedEvent() { SignalMyNamedEvent(); }
//   void SubscribeMyNamedEvent(absl::AnyInvocable<void()> callback) {
//     my_named_event_trampoline_.Subscribe(std::move(callback));
//   }
//   private:
//    SignalTrampoline<MyClass, &MyClass::SignalMyNamedEvent>
//        my_named_event_trampoline_;
//  }
//
// At caller, replace:
//     my_class_object.SignalMyNamedEvent.connect(target, function)
// with:
//     my_class_object.SubscribeMyNamedEvent([target]{ target.function(); }
// Note that the SubscribeMyNamedEvent will NOT guarantee that the target
// continues to exist; if there is any doubt about that, use a SafeInvocable:
//     my_class_object.SubscibeMyNamedEvent(
//         SafeInvocable(target.safety_flag_.flag(),
//                       [target] { target.function(); }

template <class T, auto member_signal>
class SignalTrampoline;

template <class T, sigslot::signal0<> T::* member_signal>
class SignalTrampoline<T, member_signal> : public sigslot::has_slots<> {
 public:
  explicit SignalTrampoline(T* that) {
    (that->*member_signal).connect(this, &SignalTrampoline::Notify);
  }
  void Subscribe(absl::AnyInvocable<void()> callback) {
    callbacks_.AddReceiver(std::move(callback));
  }

 private:
  void Notify() { callbacks_.Send(); }
  CallbackList<> callbacks_;
};

template <class T, typename A1, sigslot::signal1<A1> T::* member_signal>
class SignalTrampoline<T, member_signal> : public sigslot::has_slots<> {
 public:
  explicit SignalTrampoline(T* that) {
    (that->*member_signal).connect(this, &SignalTrampoline::Notify);
  }
  void Subscribe(absl::AnyInvocable<void(A1)> callback) {
    callbacks_.AddReceiver(std::move(callback));
  }

 private:
  void Notify(A1 arg1) { callbacks_.Send(arg1); }
  CallbackList<A1> callbacks_;
};

template <class T,
          typename A1,
          typename A2,
          sigslot::signal2<A1, A2> T::* member_signal>
class SignalTrampoline<T, member_signal> : public sigslot::has_slots<> {
 public:
  explicit SignalTrampoline(T* that) {
    (that->*member_signal).connect(this, &SignalTrampoline::Notify);
  }
  void Subscribe(absl::AnyInvocable<void(A1, A2)> callback) {
    callbacks_.AddReceiver(std::move(callback));
  }

 private:
  void Notify(A1 arg1, A2 arg2) { callbacks_.Send(arg1, arg2); }
  CallbackList<A1, A2> callbacks_;
};

template <class T,
          typename A1,
          typename A2,
          typename A3,
          sigslot::signal3<A1, A2, A3> T::* member_signal>
class SignalTrampoline<T, member_signal> : public sigslot::has_slots<> {
 public:
  explicit SignalTrampoline(T* that) {
    (that->*member_signal).connect(this, &SignalTrampoline::Notify);
  }
  void Subscribe(absl::AnyInvocable<void(A1, A2, A3)> callback) {
    callbacks_.AddReceiver(std::move(callback));
  }

 private:
  void Notify(A1 arg1, A2 arg2, A3 arg3) { callbacks_.Send(arg1, arg2, arg3); }
  CallbackList<A1, A2, A3> callbacks_;
};

template <class T,
          typename A1,
          typename A2,
          typename A3,
          typename A4,
          sigslot::signal4<A1, A2, A3, A4> T::* member_signal>
class SignalTrampoline<T, member_signal> : public sigslot::has_slots<> {
 public:
  explicit SignalTrampoline(T* that) {
    (that->*member_signal).connect(this, &SignalTrampoline::Notify);
  }
  void Subscribe(absl::AnyInvocable<void(A1, A2, A3, A4)> callback) {
    callbacks_.AddReceiver(std::move(callback));
  }

 private:
  void Notify(A1 arg1, A2 arg2, A3 arg3, A4 arg4) {
    callbacks_.Send(arg1, arg2, arg3, arg4);
  }
  CallbackList<A1, A2, A3, A4> callbacks_;
};

}  // namespace webrtc

#endif  // RTC_BASE_SIGSLOT_TRAMPOLINE_H_
