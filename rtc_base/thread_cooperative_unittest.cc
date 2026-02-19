/*
 *  Copyright 2026 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <memory>
#include <vector>

#include "rtc_base/event.h"
#include "rtc_base/gunit.h"
#include "rtc_base/thread.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/run_loop.h"

namespace webrtc {

// Verifies that a task can manually "yield" by posting a continuation task
// and that the continuation eventually runs.
TEST(ThreadCooperativeTest, TaskCanYieldAndResumes) {
  test::RunLoop loop;
  auto thread = Thread::Create();
  thread->Start();

  std::vector<std::string> events;

  thread->PostTask([&events, &loop, thread = thread.get()] {
    events.push_back("Start");
    // "Yield" by posting a continuation.
    thread->PostTask([&events, &loop] {
      events.push_back("Resume");
      loop.PostTask([&loop] { loop.Quit(); });
    });
    events.push_back("Yielded");
  });

  loop.Run();

  EXPECT_EQ(events, (std::vector<std::string>{"Start", "Yielded", "Resume"}));
}

// Verifies that when a task yields (posts a continuation), other pending
// tasks can run before the continuation resumes.
TEST(ThreadCooperativeTest, InterleavedTasks) {
  test::RunLoop loop;
  auto thread = Thread::Create();
  thread->Start();

  std::vector<std::string> events;

  thread->PostTask([&events, &thread] {
    events.push_back("Task1 Start");
    // "Yield" by posting a continuation.
    thread->PostTask([&events] { events.push_back("Task1 Resume"); });
  });

  // Post Task2 immediately. It should run after Task1 returns but before Task1
  // Resume.
  thread->PostTask([&events] { events.push_back("Task2"); });

  thread->PostTask([&loop] { loop.PostTask([&loop] { loop.Quit(); }); });

  loop.Run();

  EXPECT_EQ(events,
            (std::vector<std::string>{"Task1 Start", "Task2", "Task1 Resume"}));
}

// Verifies that posting a high-priority task sets the "yield requested" flag
// on the target thread, allowing a cooperative task to observe it.
TEST(ThreadCooperativeTest, HighPriorityTaskTriggersYieldRequest) {
  test::RunLoop loop;
  auto thread = Thread::Create();
  thread->Start();

  bool yield_requested = false;

  // Post a long running task that checks for yield
  thread->PostTask([&yield_requested, &loop, thread = thread.get()] {
    while (!thread->IsYieldRequested()) {
      // Busy loop/simulated work
    }
    loop.PostTask([&yield_requested, &loop] {
      yield_requested = true;
      loop.Quit();
    });
  });

  // Post a high priority task
  {
    Thread::ScopedPostTaskHighPriority high_priority;
    thread->PostTask([] {});
  }

  loop.Run();
  EXPECT_TRUE(yield_requested);
}

// Verifies that a high-priority task is executed before a regular priority task
// that was posted earlier, if the thread was busy.
TEST(ThreadCooperativeTest, HighPriorityTaskRunsFirst) {
  test::RunLoop loop;
  auto thread = Thread::Create();
  thread->Start();

  std::vector<std::string> execution_order;
  Event task1_started;
  Event continue_execution;

  // Task 1: Blocks the thread until signaled.
  thread->PostTask([&] {
    task1_started.Set();
    continue_execution.Wait(Event::kForever);
    loop.PostTask([&] { execution_order.push_back("Task1"); });
  });

  task1_started.Wait(Event::kForever);

  // Task 2: Regular priority.
  thread->PostTask(
      [&] { loop.PostTask([&] { execution_order.push_back("Task2"); }); });

  // Task 3: High priority. Should run before Task 2 because it's inserted at
  // front.
  {
    Thread::ScopedPostTaskHighPriority high_priority;
    thread->PostTask(
        [&] { loop.PostTask([&] { execution_order.push_back("Task3"); }); });
  }

  // Signal Task 1 to continue.
  continue_execution.Set();

  // Helper to quit the loop once we have 3 results.
  // We post a final task to the thread to ensure everything is flushed.
  thread->PostTask([&] { loop.PostTask([&] { loop.Quit(); }); });

  loop.Run();

  // Expect Task1 (resuming), Task3 (High Prio), Task2 (Low Prio - pushed to
  // back).
  std::vector<std::string> expected_order = {"Task1", "Task3", "Task2"};
  EXPECT_EQ(execution_order, expected_order);
}

#if GTEST_HAS_DEATH_TEST && !defined(WEBRTC_ANDROID) && RTC_DCHECK_IS_ON
TEST(ThreadCooperativeDeathTest, YieldInSynchronousBlockingCallTriggersDeath) {
  std::unique_ptr<Thread> background_thread = Thread::Create();
  background_thread->Start();
  // This executes on background_thread.
  // Now execute a synchronous blocking call on the background_thread mechanism.
  background_thread->BlockingCall([&] {
    // This lambda is executed synchronously.
    // Yielding from a top-level blocking call is allowed.
    // Yielding from a top-level synchronous blocking call is allowed.
    background_thread->IsYieldRequested();

    // Trigger nested blocking call (Depth 1).
    background_thread->BlockingCall([&] {
      // Now we are at Depth 1.
      // This violates the "no yielding in blocking call" rule.
      EXPECT_DEATH(background_thread->IsYieldRequested(), "");
    });
  });
}
#endif

}  // namespace webrtc
