/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "test/create_test_environment.h"

#include "absl/functional/overload.h"
#include "api/environment/environment_factory.h"
#include "test/create_test_field_trials.h"

namespace webrtc {

Environment CreateTestEnvironment(CreateTestEnvironmentOptions o) {
  EnvironmentFactory factory;
  std::visit(
      absl::Overload{
          [&](absl::string_view field_trials) {
            factory.Set(CreateTestFieldTrialsPtr(field_trials));
          },
          [&](FieldTrialsView* field_trials) { factory.Set(field_trials); },
      },
      o.field_trials);
  if (o.time != nullptr) {
    factory.Set(o.time->GetClock());
    factory.Set(o.time->GetTaskQueueFactory());
  }
  return factory.Create();
}

}  // namespace webrtc
