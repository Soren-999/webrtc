/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

package org.webrtc;

import androidx.annotation.Nullable;

/** Wrapper for the webrtc::Environment native class. */
public final class Environment implements AutoCloseable {
  private final long webrtcEnvRef;

  public static class Builder {
    Builder setFieldTrials(String fieldTrials) {
      this.fieldTrials = fieldTrials;
      return this;
    }

    Environment Build() {
      return new Environment(this.fieldTrials);
    }

    private @Nullable String fieldTrials;
  }

  public long ref() {
    return webrtcEnvRef;
  }

  @Override
  public void close() {
    nativeFree(webrtcEnvRef);
  }

  private Environment(@Nullable String fieldTrials) {
    this.webrtcEnvRef = nativeCreate(fieldTrials);
  }

  private static native long nativeCreate(@Nullable String fieldTrials);

  private static native void nativeFree(long webrtcEnvRef);
}
