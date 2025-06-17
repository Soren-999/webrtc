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

#include <memory>

#include "absl/strings/string_view.h"
#include "api/environment/environment.h"
#include "api/environment/environment_factory.h"
#include "api/field_trials.h"
#include "test/create_test_field_trials.h"

namespace webrtc {

Environment CreateTestEnvironment(CreateTestEnvironmentParams p) {
  return CreateEnvironment(
      std::make_unique<FieldTrials>(CreateTestFieldTrials(p.field_trials)));
}

}  // namespace webrtc
