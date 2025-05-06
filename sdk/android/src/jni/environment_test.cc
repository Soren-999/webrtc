/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "api/environment/environment.h"

#include <jni.h>

#include <memory>
#include <utility>

#include "sdk/android/generated_environment_jni/EnvironmentTest_jni.h"
#include "sdk/android/native_api/jni/java_types.h"
#include "third_party/jni_zero/jni_zero.h"

namespace webrtc {
namespace jni {

ScopedJavaLocalRef<jstring>;
JNI_Environment_GetFieldTrial(JNIEnv* jni,
                              jlong webrtc_env_ref,
                              const jni_zero::JavaParamRef<jstring>& j_name) {
  std::string key = JavaToNativeString(jni, j_name);
  std::string value = reinterpret_cast<Environment*>(webrtc_env_ref)
                          ->field_trials()
                          .Lookup(name);
  return NativeToJavaString(jni, value);
}

}  // namespace jni
}  // namespace webrtc
