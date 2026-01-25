/*
 *  Copyright (c) 2012 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

/*
 * This file contains implementations of the functions
 * WebRtcSpl_VectorBitShiftW16()
 * WebRtcSpl_VectorBitShiftW32()
 * WebRtcSpl_VectorBitShiftW32ToW16()
 * WebRtcSpl_ScaleVector()
 * WebRtcSpl_ScaleVectorWithSat()
 * WebRtcSpl_ScaleAndAddVectors()
 * WebRtcSpl_ScaleAndAddVectorsWithRoundC()
 */

#include "base/containers/auto_spanification_helper.h"
#include "base/containers/span.h"
#include "common_audio/signal_processing/include/signal_processing_library.h"

void WebRtcSpl_VectorBitShiftW16(base::span<int16_t>res,
                                 size_t length,
                                 base::span<const int16_t>in,
                                 int16_t right_shifts) {
  size_t i;

  if (right_shifts > 0) {
    for (i = length; i > 0; i--) {
      ((base::PostIncrementSpan(res))[0]) = (((base::PostIncrementSpan(in))[0]) >> right_shifts);
    }
  } else {
    for (i = length; i > 0; i--) {
      ((base::PostIncrementSpan(res))[0]) = (((base::PostIncrementSpan(in))[0]) * (1 << (-right_shifts)));
    }
  }
}

void WebRtcSpl_VectorBitShiftW32(base::span<int32_t>out_vector,
                                 size_t vector_length,
                                 base::span<const int32_t>in_vector,
                                 int16_t right_shifts) {
  size_t i;

  if (right_shifts > 0) {
    for (i = vector_length; i > 0; i--) {
      ((base::PostIncrementSpan(out_vector))[0]) = (((base::PostIncrementSpan(in_vector))[0]) >> right_shifts);
    }
  } else {
    for (i = vector_length; i > 0; i--) {
      ((base::PostIncrementSpan(out_vector))[0]) = (((base::PostIncrementSpan(in_vector))[0]) << (-right_shifts));
    }
  }
}

void WebRtcSpl_VectorBitShiftW32ToW16(base::span<int16_t>out,
                                      size_t length,
                                      base::span<const int32_t>in,
                                      int right_shifts) {
  size_t i;
  int32_t tmp_w32;

  if (right_shifts >= 0) {
    for (i = length; i > 0; i--) {
      tmp_w32 = ((base::PostIncrementSpan(in))[0]) >> right_shifts;
      ((base::PostIncrementSpan(out))[0]) = WebRtcSpl_SatW32ToW16(tmp_w32);
    }
  } else {
    int left_shifts = -right_shifts;
    for (i = length; i > 0; i--) {
      tmp_w32 = ((base::PostIncrementSpan(in))[0]) << left_shifts;
      ((base::PostIncrementSpan(out))[0]) = WebRtcSpl_SatW32ToW16(tmp_w32);
    }
  }
}

void WebRtcSpl_ScaleVector(base::span<const int16_t>in_vector,
                           base::span<int16_t>out_vector,
                           int16_t gain,
                           size_t in_vector_length,
                           int16_t right_shifts) {
  // Performs vector operation: out_vector = (gain*in_vector)>>right_shifts
  size_t i;
  base::span<const int16_t>inptr;
  base::span<int16_t>outptr;

  inptr = in_vector;
  outptr = out_vector;

  for (i = 0; i < in_vector_length; i++) {
    (base::PostIncrementSpan(outptr))[0] = (int16_t)(((base::PostIncrementSpan(inptr))[0] * gain) >> right_shifts);
  }
}

void WebRtcSpl_ScaleVectorWithSat(base::span<const int16_t>in_vector,
                                  base::span<int16_t>out_vector,
                                  int16_t gain,
                                  size_t in_vector_length,
                                  int16_t right_shifts) {
  // Performs vector operation: out_vector = (gain*in_vector)>>right_shifts
  size_t i;
  base::span<const int16_t>inptr;
  base::span<int16_t>outptr;

  inptr = in_vector;
  outptr = out_vector;

  for (i = 0; i < in_vector_length; i++) {
    (base::PostIncrementSpan(outptr))[0] = WebRtcSpl_SatW32ToW16(((base::PostIncrementSpan(inptr))[0] * gain) >> right_shifts);
  }
}

void WebRtcSpl_ScaleAndAddVectors(base::span<const int16_t>in1,
                                  int16_t gain1,
                                  int shift1,
                                  base::span<const int16_t>in2,
                                  int16_t gain2,
                                  int shift2,
                                  base::span<int16_t>out,
                                  size_t vector_length) {
  // Performs vector operation: out = (gain1*in1)>>shift1 + (gain2*in2)>>shift2
  size_t i;
  base::span<const int16_t>in1ptr;
  base::span<const int16_t>in2ptr;
  base::span<int16_t>outptr;

  in1ptr = in1;
  in2ptr = in2;
  outptr = out;

  for (i = 0; i < vector_length; i++) {
    (base::PostIncrementSpan(outptr))[0] = (int16_t)((gain1 * (base::PostIncrementSpan(in1ptr))[0]) >> shift1) +
                (int16_t)((gain2 * (base::PostIncrementSpan(in2ptr))[0]) >> shift2);
  }
}

// C version of WebRtcSpl_ScaleAndAddVectorsWithRound() for generic platforms.
int WebRtcSpl_ScaleAndAddVectorsWithRoundC(base::span<const int16_t>in_vector1,
                                           int16_t in_vector1_scale,
                                           base::span<const int16_t>in_vector2,
                                           int16_t in_vector2_scale,
                                           int right_shifts,
                                           base::span<int16_t>out_vector,
                                           size_t length) {
  size_t i = 0;
  int round_value = (1 << right_shifts) >> 1;

  if (in_vector1 == NULL || in_vector2 == NULL || out_vector == NULL ||
      length == 0 || right_shifts < 0) {
    return -1;
  }

  for (i = 0; i < length; i++) {
    out_vector[i] =
        (int16_t)((in_vector1[i] * in_vector1_scale +
                   in_vector2[i] * in_vector2_scale + round_value) >>
                  right_shifts);
  }

  return 0;
}
