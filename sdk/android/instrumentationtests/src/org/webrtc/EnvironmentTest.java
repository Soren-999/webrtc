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

import static org.junit.Assert.assertEquals;

import androidx.test.InstrumentationRegistry;
import androidx.test.filters.SmallTest;
import org.junit.Test;

public class EnvironmentTest {
  @SmallTest
  @Test
  public void testCloseIsIdempotent() {
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .createInitializationOptions());

    Environment webrtcEnv = Environment.builder().build();
    webrtcEnv.close();
    webrtcEnv.close();
  }

  @SmallTest
  @Test
  public void testUsesGlobalFieldTrialsByDefault() {
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .setFieldTrials("WebRTC-TestFieldTrial/Global/")
            .createInitializationOptions());

    try (Environment webrtcEnv = Environment.builder().build()) {
      assertEquals("Global", EnvironmentHelper.getFieldTrial(webrtcEnv, "WebRTC-TestFieldTrial"));
    }
  }

  @SmallTest
  @Test
  public void testUsesGlobalFieldTrialsWhenNullFieldTrialsProvided() {
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .setFieldTrials("WebRTC-TestFieldTrial/Global/")
            .createInitializationOptions());

    try (Environment webrtcEnv = Environment.builder().setFieldTrials(null).build()) {
      assertEquals("Global", EnvironmentHelper.getFieldTrial(webrtcEnv, "WebRTC-TestFieldTrial"));
    }
  }

  @SmallTest
  @Test
  public void testUsesPropagatedFieldTrialsWhenSet() {
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .setFieldTrials("WebRTC-TestFieldTrial/Global/")
            .createInitializationOptions());

    try (Environment webrtcEnv =
        Environment.builder().setFieldTrials("WebRTC-TestFieldTrial/Propagated/").build()) {
      assertEquals(
          "Propagated", EnvironmentHelper.getFieldTrial(webrtcEnv, "WebRTC-TestFieldTrial"));
    }
  }
}
