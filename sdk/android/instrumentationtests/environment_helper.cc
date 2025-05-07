/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include <jni.h>

#include <memory>
#include <utility>

#include "api/environment/environment.h"
#include "api/field_trials_registry.h"
#include "sdk/android/generated_environment_helper_jni/EnvironmentHelper_jni.h"
#include "sdk/android/native_api/jni/java_types.h"
#include "system_wrappers/include/field_trial.h"
#include "third_party/jni_zero/jni_zero.h"

namespace webrtc {
namespace jni {

ScopedJavaLocalRef<jstring> JNI_EnvironmentHelper_GetFieldTrial(
    JNIEnv* jni,
    jlong webrtc_env_ref,
    const jni_zero::JavaParamRef<jstring>& j_name) {
  std::string key = JavaToNativeString(jni, j_name);

  // Rely on the fact that Environment created from java can use either
  // `FieldTrials` or default `FieldTrialBasedConfig` both are derived from the
  // `FieldTrialsRegistry`.
  auto& field_trials = static_cast<const FieldTrialsRegistry&>(
      reinterpret_cast<Environment*>(webrtc_env_ref)->field_trials());

  // This function (GetFieldTrial) is test-only, so allow whatever field trial
  // is queried.
  field_trial::FieldTrialsAllowedInScopeForTesting allow_global({key});
  const_cast<FieldTrialsRegistry&>(field_trials).RegisterKeysForTesting({key});
  std::string value = field_trials.Lookup(key);
  return NativeToJavaString(jni, value);
}

}  // namespace jni
}  // namespace webrtc
