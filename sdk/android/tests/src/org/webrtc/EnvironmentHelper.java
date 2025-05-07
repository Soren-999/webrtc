/*
 *  Copyright 2025 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

package org.webrtc;

public class EnvironmentHelper {
  public static String getFieldTrial(Environment webrtcEnv, String name) {
    return nativeGetFieldTrial(webrtcEnv.ref(), name);
  }

  private static native String nativeGetFieldTrial(long webrtcEnvRef, String name);
}
