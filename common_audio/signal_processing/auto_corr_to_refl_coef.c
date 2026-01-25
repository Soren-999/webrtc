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
 * This file contains the function WebRtcSpl_AutoCorrToReflCoef().
 * The description header can be found in signal_processing_library.h
 *
 */

#include "base/containers/auto_spanification_helper.h"
#include "base/containers/span.h"
#include "common_audio/signal_processing/include/signal_processing_library.h"

void WebRtcSpl_AutoCorrToReflCoef(base::span<const int32_t>R, int use_order, base::span<int16_t>K) {
  int i, n;
  int16_t tmp;
  base::span<const int32_t>rptr;
  int32_t L_num, L_den;
  base::span<int16_t>w1ptr, ACF[WEBRTC_SPL_MAX_LPC_ORDER],
      P[WEBRTC_SPL_MAX_LPC_ORDER], W[WEBRTC_SPL_MAX_LPC_ORDER];

  // Initialize loop and pointers.
  acfptr = ACF;
  rptr = R;
  pptr = P;
  p1ptr = &P[1];
  w1ptr = base::span<int16_t>(W).subspan(1u);
  wptr = w1ptr;

  // First loop; n=0. Determine shifting.
  tmp = WebRtcSpl_NormW32( R[0]);
   acfptr[0] = (int16_t)(((base::PostIncrementSpan(rptr))[0] << tmp) >> 16);
  (base::PostIncrementSpan(pptr))[0] = (base::PostIncrementSpan(acfptr))[0];

  // Initialize ACF, P and W.
  for (i = 1; i <= use_order; i++) {
     acfptr[0] = (int16_t)(((base::PostIncrementSpan(rptr))[0] << tmp) >> 16);
    (base::PostIncrementSpan(wptr))[0] =  acfptr[0];
    (base::PostIncrementSpan(pptr))[0] = (base::PostIncrementSpan(acfptr))[0];
  }

  // Compute reflection coefficients.
  for (n = 1; n <= use_order; n++, base::PostIncrementSpan(K)) {
    tmp = WEBRTC_SPL_ABS_W16(*p1ptr);
    if ( P[0] < tmp) {
      for (i = n; i <= use_order; i++)
        (base::PostIncrementSpan(K))[0] = 0;

      return;
    }

    // Division: WebRtcSpl_div(tmp, *P)
     K[0] = 0;
    if (tmp != 0) {
      L_num = tmp;
      L_den =  P[0];
      i = 15;
      while (i--) {
        ( K[0]) <<= 1;
        L_num <<= 1;
        if (L_num >= L_den) {
          L_num -= L_den;
          ( K[0])++;
        }
      }
      if (*p1ptr > 0)
         K[0] = - K[0];
    }

    // Last iteration; don't do Schur recursion.
    if (n == use_order)
      return;

    // Schur recursion.
    pptr = P;
    wptr = w1ptr;
    tmp = (int16_t)(((int32_t)*p1ptr * (int32_t) K[0] + 16384) >> 15);
     pptr[0] = WebRtcSpl_AddSatW16( pptr[0], tmp);
    base::PostIncrementSpan(pptr);
    for (i = 1; i <= use_order - n; i++) {
      tmp = (int16_t)(((int32_t) wptr[0] * (int32_t) K[0] + 16384) >> 15);
       pptr[0] = WebRtcSpl_AddSatW16( (pptr .subspan( 1u)[0]), tmp);
      base::PostIncrementSpan(pptr);
      tmp = (int16_t)(((int32_t) pptr[0] * (int32_t) K[0] + 16384) >> 15);
       wptr[0] = WebRtcSpl_AddSatW16( wptr[0], tmp);
      base::PostIncrementSpan(wptr);
    }
  }
}
