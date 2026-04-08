/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef RTC_BASE_THREAD_BASE_H_
#define RTC_BASE_THREAD_BASE_H_

#include <string>

namespace webrtc {

// ThreadBase provides a minimal interface for thread identification.
// It allows low-level components like logging to retrieve thread properties
// without depending on the full Thread class or ThreadManager.
class ThreadBase {
 public:
  virtual ~ThreadBase() = default;

  // Returns the name of the thread.
  virtual const std::string& name() const = 0;

  // Returns the ThreadBase instance for the current thread.
  static ThreadBase* Current();

  // Sets the ThreadBase instance for the current thread.
  static void SetCurrent(ThreadBase* thread);
};

}  // namespace webrtc

#endif  // RTC_BASE_THREAD_BASE_H_
