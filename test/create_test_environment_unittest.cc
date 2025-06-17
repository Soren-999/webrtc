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

#include <string>

#include "absl/flags/declare.h"
#include "absl/flags/flag.h"
#include "absl/strings/string_view.h"
#include "api/environment/environment.h"
#include "api/field_trials_registry.h"
#include "test/gtest.h"

// Declare but do not explicitly include the definition of this flag as
// `CreateTestEnvironment` has to depend on the definition of this flag.
ABSL_DECLARE_FLAG(std::string, force_fieldtrials);

namespace webrtc {
namespace {

// Flags are globals. To prevent altering behavior of other tests in the same
// binary when --force_fieldtrials flag is used, ensure flag is reset to the
// previous value after unit tests here runs.
class ScopedSetFlag {
 public:
  explicit ScopedSetFlag(absl::string_view value) {
    old_value_ = absl::GetFlag(FLAGS_force_fieldtrials);
    absl::SetFlag(&FLAGS_force_fieldtrials, value);
  }

  ~ScopedSetFlag() { absl::SetFlag(&FLAGS_force_fieldtrials, old_value_); }

 private:
  std::string old_value_;
};

TEST(CreateTestEnvironmentTest, DefaultEnvironmentUsesCommandLineFlag) {
  ScopedSetFlag override_flag("Trial1/Value1/Trial2/Value2/");
  Environment env = CreateTestEnvironment();

  const_cast<FieldTrialsRegistry&>(
      static_cast<const FieldTrialsRegistry&>(env.field_trials()))
      .RegisterKeysForTesting({"Trial1", "Trial2"});
  EXPECT_EQ(env.field_trials().Lookup("Trial1"), "Value1");
  EXPECT_EQ(env.field_trials().Lookup("Trial2"), "Value2");
}

TEST(CreateTestEnvironmentTest,
     ConstructionParameterTakesPrecedenceOverCommandLine) {
  ScopedSetFlag override_flag("TrialCommon/ValueF/TrialFlag/FlagValue/");
  Environment env = CreateTestEnvironment(
      {.field_trials =
           "TrialCommon/ValueC/TrialConstructor/ConstructorValue/"});

  const_cast<FieldTrialsRegistry&>(
      static_cast<const FieldTrialsRegistry&>(env.field_trials()))
      .RegisterKeysForTesting({"TrialCommon", "TrialFlag", "TrialConstructor"});
  EXPECT_EQ(env.field_trials().Lookup("TrialCommon"), "ValueC");
  EXPECT_EQ(env.field_trials().Lookup("TrialFlag"), "FlagValue");
  EXPECT_EQ(env.field_trials().Lookup("TrialConstructor"), "ConstructorValue");
}

}  // namespace
}  // namespace webrtc
