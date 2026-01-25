/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "base/containers/auto_spanification_helper.h"
#include "base/containers/span.h"
#include "common_audio/signal_processing/include/signal_processing_library.h"

void WebRtcSpl_ReverseOrderMultArrayElements(base::span<int16_t>out,
                                             base::span<const int16_t>in,
                                             const int16_t* win,
                                             size_t vector_length,
                                             int16_t right_shifts) {
  size_t i;
  base::span<int16_t>outptr = out;
  base::span<const int16_t>inptr = in;
  const int16_t* winptr = win;
  for (i = 0; i < vector_length; i++) {
    (base::PostIncrementSpan(outptr))[0] = (int16_t)(((base::PostIncrementSpan(inptr))[0] * *winptr--) >> right_shifts);
  }
}

void WebRtcSpl_ElementwiseVectorMult(base::span<int16_t>out,
                                     base::span<const int16_t>in,
                                     base::span<const int16_t>win,
                                     size_t vector_length,
                                     int16_t right_shifts) {
  size_t i;
  base::span<int16_t>outptr = out;
  base::span<const int16_t>inptr = in;
  base::span<const int16_t>winptr = win;
  for (i = 0; i < vector_length; i++) {
    (base::PostIncrementSpan(outptr))[0] = (int16_t)(((base::PostIncrementSpan(inptr))[0] * (base::PostIncrementSpan(winptr))[0]) >> right_shifts);
  }
}

void WebRtcSpl_AddVectorsAndShift(base::span<int16_t>out,
                                  base::span<const int16_t>in1,
                                  base::span<const int16_t>in2,
                                  size_t vector_length,
                                  int16_t right_shifts) {
  size_t i;
  base::span<int16_t>outptr = out;
  base::span<const int16_t>in1ptr = in1;
  base::span<const int16_t>in2ptr = in2;
  for (i = vector_length; i > 0; i--) {
    ((base::PostIncrementSpan(outptr))[0]) = (int16_t)((((base::PostIncrementSpan(in1ptr))[0]) + ((base::PostIncrementSpan(in2ptr))[0])) >> right_shifts);
  }
}

void WebRtcSpl_AddAffineVectorToVector(base::span<int16_t>out,
                                       base::span<const int16_t>in,
                                       int16_t gain,
                                       int32_t add_constant,
                                       int16_t right_shifts,
                                       size_t vector_length) {
  size_t i;

  for (i = 0; i < vector_length; i++) {
    out[i] += (int16_t)((in[i] * gain + add_constant) >> right_shifts);
  }
}

void WebRtcSpl_AffineTransformVector(base::span<int16_t>out,
                                     base::span<const int16_t>in,
                                     int16_t gain,
                                     int32_t add_constant,
                                     int16_t right_shifts,
                                     size_t vector_length) {
  size_t i;

  for (i = 0; i < vector_length; i++) {
    out[i] = (int16_t)((in[i] * gain + add_constant) >> right_shifts);
  }
}
