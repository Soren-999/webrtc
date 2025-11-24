/*
 *  Copyright 2019 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "test/time_controller/simulated_time_controller.h"

#include <memory>
#include <string>
#include <utility>

#include "api/task_queue/task_queue_factory.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/checks.h"
#include "rtc_base/socket_server.h"
#include "rtc_base/thread.h"
#include "rtc_base/time_utils.h"
#include "system_wrappers/include/clock.h"
#include "test/time_controller/simulated_time_controller_local.h"

namespace webrtc {

GlobalSimulatedTimeController::GlobalSimulatedTimeController(
    Timestamp start_time)
    : local_simulated_time_controller_(start_time) {
  global_clock_.SetTime(start_time);
}

GlobalSimulatedTimeController::~GlobalSimulatedTimeController() = default;

Clock* GlobalSimulatedTimeController::GetClock() {
  return local_simulated_time_controller_.GetClock();
}

TaskQueueFactory* GlobalSimulatedTimeController::GetTaskQueueFactory() {
  return local_simulated_time_controller_.GetTaskQueueFactory();
}

std::unique_ptr<Thread> GlobalSimulatedTimeController::CreateThread(
    const std::string& name,
    std::unique_ptr<SocketServer> socket_server) {
  return local_simulated_time_controller_.CreateThread(
      name, std::move(socket_server));
}

Thread* GlobalSimulatedTimeController::GetMainThread() {
  return local_simulated_time_controller_.GetMainThread();
}

void GlobalSimulatedTimeController::AdvanceTime(TimeDelta duration) {
  local_simulated_time_controller_.AdvanceTime(
      duration, [this](TimeDelta delta) {
        global_clock_.AdvanceTime(delta);
        RTC_DCHECK_EQ(
            local_simulated_time_controller_.GetClock()->TimeInMicroseconds(),
            TimeMicros());
      });
}

void GlobalSimulatedTimeController::SkipForwardBy(TimeDelta duration) {
  local_simulated_time_controller_.SkipForwardBy(duration);
  global_clock_.AdvanceTime(duration);
  RTC_DCHECK_EQ(
      local_simulated_time_controller_.GetClock()->TimeInMicroseconds(),
      TimeMicros());
}

}  // namespace webrtc
