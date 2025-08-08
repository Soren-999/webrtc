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

#include <memory>
#include <utility>
#include <variant>

#include "absl/strings/string_view.h"
#include "api/environment/environment.h"
#include "api/environment/environment_factory.h"
#include "api/test/time_controller.h"
#include "test/create_test_field_trials.h"

namespace webrtc {

// Creates Environment for unittests. Uses test specific defaults unlike the
// production CreateEnvironment.
// Supports test only class TimeController to testing with simulated time.
struct CreateTestEnvironmentOptions {
  std::variant<absl::string_view, FieldTrialsView*> field_trials;
  TimeController* time = nullptr;
};
Environment CreateTestEnvironment(CreateTestEnvironmentOptions o = {});

// Another api, similar to CreateEnvironment, but additionally support
// string_view parameter to set field trials, and reference to TimeController
// to set Clock and TaskQueueFactory
// Bonus: api is similar to CreateEnvironment.
// Minus: more hard to reason template magic.
template <typename... Utilities>
Environment CreateTestEnvironment2(Utilities&&... utilities);

namespace webrtc_create_test_environment_internal {

struct TestEnvironmentFactory {
 public:
  // SetOne utilities

  // absl::string_view unconditionally imply field trials....
  // That might be subtle, in particular if we add another utility that also
  // has natural string representation, e.g., 'proto configuration' in addition
  // to 'experiments via field trials'.
  void SetOne(absl::string_view ft) {
    factory_.Set(CreateTestFieldTrialsPtr(absl::string_view(ft)));
  }

  void SetOne(TimeController& time) {
    factory_.Set(time.GetClock());
    factory_.Set(time.GetTaskQueueFactory());
  }

  // Question: Should use references to avoid need of handling nullptr,
  // or should use pointers for compatibility with `CreateEnvironment`
  // ... or both... or convert CreateEnvironment to use references for
  // parameters passed without ownership too.
  void SetOne(FieldTrialsView& ft) {
    factory_.Set(&ft);
    field_trials_are_configured_ = true;
  }

  void SetOne(std::unique_ptr<FieldTrialsView> ft) {
    if (ft != nullptr) {
      field_trials_are_configured_ = true;
    }
    factory_.Set(std::move(ft));
  }

  void SetOne(Clock& clock) { factory_.Set(&clock); }
  // TODO(danilchap): Add Other SetOne utilities that forwards call to
  // `factory_.Set` May be it is possible to add them using template magic, but
  // that a) is not as simple as it seems b) hides documentation what parameter
  // types are supported.

  void Set() {}

  template <typename FirstUtility, typename... Utilities>
  void Set(FirstUtility&& first, Utilities&&... utilities) {
    SetOne(std::forward<FirstUtility>(first));
    Set(std::forward<Utilities>(utilities)...);
  }

  Environment Create() {
    if (!field_trials_are_configured_) {
      // Use test specific defaults field trials when unspecified
      factory_.Set(CreateTestFieldTrialsPtr());
    }
    return factory_.Create();
  }

 private:
  EnvironmentFactory factory_;
  bool field_trials_are_configured_ = false;
};

}  // namespace webrtc_create_test_environment_internal

template <typename... Utilities>
Environment CreateTestEnvironment2(Utilities&&... utilities) {
  webrtc_create_test_environment_internal::TestEnvironmentFactory s;
  s.Set(std::forward<Utilities>(utilities)...);
  return s.Create();
}

}  // namespace webrtc

#endif  // TEST_CREATE_TEST_ENVIRONMENT_H_
