/*
 *  Copyright 2026 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_base/thread_base.h"

#include "absl/base/attributes.h"
#include "absl/base/config.h"

#if defined(ABSL_HAVE_THREAD_LOCAL)

namespace webrtc {
namespace {

ABSL_CONST_INIT thread_local ThreadBase* g_current_thread = nullptr;

}  // namespace

ThreadBase* ThreadBase::Current() {
  return g_current_thread;
}

void ThreadBase::SetCurrent(ThreadBase* thread) {
  g_current_thread = thread;
}

}  // namespace webrtc

#elif defined(WEBRTC_POSIX)

#include <pthread.h>

#include "rtc_base/checks.h"

namespace webrtc {
namespace {

ABSL_CONST_INIT pthread_key_t g_thread_ptr_tls = 0;

void InitializeTls() {
  RTC_CHECK(pthread_key_create(&g_thread_ptr_tls, nullptr) == 0);
}

pthread_key_t GetThreadPtrTls() {
  static pthread_once_t init_once = PTHREAD_ONCE_INIT;
  RTC_CHECK(pthread_once(&init_once, &InitializeTls) == 0);
  return g_thread_ptr_tls;
}

}  // namespace

ThreadBase* ThreadBase::Current() {
  return static_cast<ThreadBase*>(pthread_getspecific(GetThreadPtrTls()));
}

void ThreadBase::SetCurrent(ThreadBase* thread) {
  pthread_setspecific(GetThreadPtrTls(), thread);
}

}  // namespace webrtc

#else
#error Unsupported platform
#endif
