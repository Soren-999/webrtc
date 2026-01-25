/*
 *  Copyright (c) 2011 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

/*
 * This file contains the function WebRtcSpl_ReflCoefToLpc().
 * The description header can be found in signal_processing_library.h
 *
 */

#include <array>
#include "base/containers/auto_spanification_helper.h"
#include "base/containers/span.h"
#include "common_audio/signal_processing/include/signal_processing_library.h"

void WebRtcSpl_ReflCoefToLpc(base::span<const int16_t>k, int use_order, base::span<int16_t>a) {
  std::array<int16_t, WEBRTC_SPL_MAX_LPC_ORDER + 1> any;
  base::span<int16_t>anyptr;
  base::span<const int16_t>kptr;
  int m, i;

  kptr = k;
   a[0] = 4096;  // i.e., (Word16_MAX >> 3)+1.
   any[0] =  a[0];
  a[1] =  k[0] >> 3;

  for (m = 1; m < use_order; m++) {
    base::PostIncrementSpan(kptr);
    aptr = a;
    base::PostIncrementSpan(aptr);
    aptr2 = (&a).data()[m];
    anyptr = any;
    base::PostIncrementSpan(anyptr);

    any[m + 1] =  kptr[0] >> 3;
    for (i = 0; i < m; i++) {
       anyptr[0] =  aptr[0] + (int16_t)((*aptr2 *  kptr[0]) >> 15);
      base::PostIncrementSpan(anyptr);
      base::PostIncrementSpan(aptr);
      aptr2--;
    }

    aptr = a;
    anyptr = any;
    for (i = 0; i < (m + 2); i++) {
       aptr[0] =  anyptr[0];
      base::PostIncrementSpan(aptr);
      base::PostIncrementSpan(anyptr);
    }
  }
}
