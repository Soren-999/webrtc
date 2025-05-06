/*
 *  Copyright 2017 The WebRTC project authors. All Rights Reserved.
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

public class PeerConnectionFactoryTest {
  @SmallTest
  @Test
  public void testInitialize() {
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .createInitializationOptions());
  }

  @SmallTest
  @Test
  public void testInitializeTwice() {
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .createInitializationOptions());
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .createInitializationOptions());
  }

  @SmallTest
  @Test
  public void testInitializeTwiceWithTracer() {
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setEnableInternalTracer(true)
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .createInitializationOptions());
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setEnableInternalTracer(true)
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .createInitializationOptions());
  }

  @SmallTest
  @Test
  public void testInitializeWithTracerAndShutdown() {
    PeerConnectionFactory.initialize(
        PeerConnectionFactory.InitializationOptions.builder(
                InstrumentationRegistry.getTargetContext())
            .setEnableInternalTracer(true)
            .setNativeLibraryName(TestConstants.NATIVE_LIBRARY)
            .createInitializationOptions());
    PeerConnectionFactory.shutdownInternalTracer();
  }

  @SmallTest
  @Test
  public void testEnvironmentUsesGlobalFieldTrialsByDefault() {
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
  public void testEnvironmentUsesPropagatedFieldTrialsWhenSet() {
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

  @SmallTest
  @Test
  public void testEnvironmentCanBeUsedWithoutPeerConnectionFactory() {
    try (Environment webrtcEnv =
        Environment.builder().setFieldTrials("WebRTC-TestFieldTrial/Propagated/").build()) {
      assertEquals(
          "Propagated", EnvironmentHelper.getFieldTrial(webrtcEnv, "WebRTC-TestFieldTrial"));
    }
  }
}
