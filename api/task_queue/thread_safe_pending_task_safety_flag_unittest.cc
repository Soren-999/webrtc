/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/task_queue/thread_safe_pending_task_safety_flag.h"

#include <optional>
#include <utility>

#include "absl/functional/any_invocable.h"
#include "api/units/time_delta.h"
#include "rtc_base/checks.h"
#include "rtc_base/event.h"
#include "rtc_base/task_queue_for_test.h"
#include "test/gmock.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

using ::testing::MockFunction;

constexpr TimeDelta kAlmostForever = TimeDelta::Seconds(1);

TEST(ThreadSafePendingTaskSafetyFlagTest, CanRunTaskBeforeCanceled) {
  ThreadSafePendingTaskSafetyFlag safety;
  bool run = false;
  absl::AnyInvocable<void() &&> task = SafeTask(safety, [&] { run = true; });

  std::move(task)();

  EXPECT_TRUE(run);

  // Cleanup
  safety.SetNotAlive();
}

TEST(ThreadSafePendingTaskSafetyFlagTest, DoesntRunTaskAfterCanceled) {
  ThreadSafePendingTaskSafetyFlag safety;
  bool run = false;
  absl::AnyInvocable<void() &&> task = SafeTask(safety, [&] { run = true; });
  safety.SetNotAlive();

  std::move(task)();

  EXPECT_FALSE(run);
}

TEST(ThreadSafePendingTaskSafetyFlagTest, DoesntRunTaskCreatedAfterCanceled) {
  ThreadSafePendingTaskSafetyFlag safety;
  safety.SetNotAlive();
  bool run = false;
  absl::AnyInvocable<void() &&> task = SafeTask(safety, [&] { run = true; });

  std::move(task)();

  EXPECT_FALSE(run);
}

TEST(ThreadSafePendingTaskSafetyFlagTest, StartedTaskBlocksCancelAll) {
  ThreadSafePendingTaskSafetyFlag safety;
  Event task_started;
  Event unblock_task;
  absl::AnyInvocable<void() &&> task = SafeTask(safety, [&] {
    task_started.Set();
    unblock_task.Wait(kAlmostForever);
  });

  TaskQueueForTest thread1;
  thread1.PostTask(std::move(task));
  // Wait until task started before trying to cancel it.
  task_started.Wait(kAlmostForever);

  // Cancel on a dedicated thread to avoid blocking main thread.
  TaskQueueForTest thread2;
  Event canceled;
  thread2.PostTask([&] {
    safety.SetNotAlive();
    canceled.Set();
  });

  // Expect thread2 is blocked.
  EXPECT_FALSE(canceled.Wait(TimeDelta::Millis(50)));

  // Unblock the task, so that it can finish.
  unblock_task.Set();

  // In a short while SetNotAlive should return
  EXPECT_TRUE(canceled.Wait(TimeDelta::Millis(10)));
}

TEST(ThreadSafePendingTaskSafetyFlagTest, StartedTaskBlocksMultipleCancelAll) {
  ThreadSafePendingTaskSafetyFlag safety;
  Event task_started;
  Event unblock_task;
  absl::AnyInvocable<void() &&> task = SafeTask(safety, [&] {
    task_started.Set();
    unblock_task.Wait(kAlmostForever);
  });

  TaskQueueForTest thread1;
  thread1.PostTask(std::move(task));
  // Wait until task started before trying to cancel it.
  task_started.Wait(kAlmostForever);

  // Cancel on a dedicated thread to avoid blocking main thread.
  TaskQueueForTest thread2;
  Event canceled2;
  thread2.PostTask([&] {
    safety.SetNotAlive();
    canceled2.Set();
  });

  // Cancel on another thread too.
  TaskQueueForTest thread3;
  Event canceled3;
  thread3.PostTask([&] {
    safety.SetNotAlive();
    canceled3.Set();
  });

  // Expect thread2 and thread3 are blocked.
  EXPECT_FALSE(canceled2.Wait(TimeDelta::Millis(50)));
  // The main thread was already idling for 50ms, no need to double that time.
  EXPECT_FALSE(canceled3.Wait(TimeDelta::Zero()));

  // Unblock the task, so that it can finish.
  unblock_task.Set();

  // In a short while SetNotAlive should return for both threads.
  EXPECT_TRUE(canceled2.Wait(TimeDelta::Millis(10)));
  EXPECT_TRUE(canceled3.Wait(TimeDelta::Zero()));
}

TEST(ThreadSafePendingTaskSafetyFlagTest, MultipleStartedTaskBlocksCancelAll) {
  ThreadSafePendingTaskSafetyFlag safety;

  TaskQueueForTest thread1;
  Event task_started1;
  Event unblock_task1;
  thread1.PostTask(SafeTask(safety, [&] {
    task_started1.Set();
    unblock_task1.Wait(kAlmostForever);
  }));

  TaskQueueForTest thread2;
  Event task_started2;
  Event unblock_task2;
  thread2.PostTask(SafeTask(safety, [&] {
    task_started2.Set();
    unblock_task2.Wait(kAlmostForever);
  }));

  // Wait until task are started before trying to cancel it.
  task_started1.Wait(kAlmostForever);
  task_started2.Wait(kAlmostForever);

  // Cancel on a dedicated thread to avoid blocking main thread.
  TaskQueueForTest thread3;
  Event canceled;
  thread2.PostTask([&] {
    safety.SetNotAlive();
    canceled.Set();
  });

  // Expect thread that is trying to canel tasks is blocked.
  EXPECT_FALSE(canceled.Wait(TimeDelta::Millis(50)));

  // Unblock one task, expect thread is still blocked because of the 2nd task.
  unblock_task1.Set();
  EXPECT_FALSE(canceled.Wait(TimeDelta::Millis(50)));

  unblock_task2.Set();

  // In a short while SetNotAlive should return.
  EXPECT_TRUE(canceled.Wait(TimeDelta::Millis(10)));
}

#if RTC_DCHECK_IS_ON && GTEST_HAS_DEATH_TEST && !defined(WEBRTC_ANDROID)
TEST(ThreadSafePendingTaskSafetyFlagDeathTest, CrashIfDestroyedBeforeCanceled) {
  std::optional<ThreadSafePendingTaskSafetyFlag> safety(std::in_place);

  EXPECT_DEATH(safety = std::nullopt, "");

  // Cleanup.
  safety->SetNotAlive();
}
#endif

}  // namespace
}  // namespace webrtc
