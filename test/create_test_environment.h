/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef TEST_CREATE_TEST_ENVIRONMENT_H_
#define TEST_CREATE_TEST_ENVIRONMENT_H_

#include "absl/strings/string_view.h"
#include "api/environment/environment.h"

namespace webrtc {

// Creates Environment with test-specifc defaults.
//
// The intention of this function is to be easy to use default source of
// Environment in tests.
struct CreateTestEnvironmentParams {
  absl::string_view field_trials;
};
Environment CreateTestEnvironment(CreateTestEnvironmentParams p = {});

}  // namespace webrtc

#endif  // TEST_CREATE_TEST_ENVIRONMENT_H_
