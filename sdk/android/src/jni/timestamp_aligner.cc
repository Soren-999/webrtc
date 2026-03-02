/*
 *  Copyright 2018 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "rtc_base/timestamp_aligner.h"

#include <jni.h>

#include "api/environment/environment.h"
#include "rtc_base/time_utils.h"
#include "sdk/android/generated_video_jni/TimestampAligner_jni.h"
#include "sdk/android/native_api/jni/java_types.h"

namespace webrtc {
namespace jni {

static jlong JNI_TimestampAligner_CreateTimestampAligner(JNIEnv* env) {
  return NativeToJavaPointer(new TimestampAligner);
}

static void JNI_TimestampAligner_ReleaseTimestampAligner(
    JNIEnv* env,
    jlong timestamp_aligner) {
  delete reinterpret_cast<TimestampAligner*>(timestamp_aligner);
}

static jlong JNI_TimestampAligner_TranslateTimestamp(JNIEnv* env,
                                                     jlong webrtcEnvRef,
                                                     jlong timestamp_aligner,
                                                     jlong camera_time_ns) {
  const auto& webrtc_env = *reinterpret_cast<const Environment*>(webrtcEnvRef);
  return reinterpret_cast<TimestampAligner*>(timestamp_aligner)
             ->TranslateTimestamp(camera_time_ns / kNumNanosecsPerMicrosec,
                                  webrtc_env.clock().TimeInMicroseconds()) *
         kNumNanosecsPerMicrosec;
}

}  // namespace jni
}  // namespace webrtc
