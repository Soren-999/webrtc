/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/audio_processing/aec3/neural_residual_echo_estimator/neural_residual_echo_estimator_test_helper.h"

#include <memory>
#include <string>

#include "api/audio/neural_residual_echo_estimator.h"
#include "api/audio/neural_residual_echo_estimator_creator.h"
#include "rtc_base/checks.h"
#include "test/testsupport/file_utils.h"
#include "third_party/tflite/src/tensorflow/lite/kernels/register.h"
#include "third_party/tflite/src/tensorflow/lite/model_builder.h"

namespace webrtc {

std::unique_ptr<NeuralResidualEchoEstimator>
CreateNeuralResidualEchoEstimatorForTest() {
  std::string model_path = test::ResourcePath(
      "audio_processing/aec3/noop_ml_aec_model_for_testing", "tflite");
  static auto* op_resolver = new tflite::ops::builtin::BuiltinOpResolver();
  static auto* model =
      tflite::FlatBufferModel::BuildFromFile(model_path.c_str()).release();
  RTC_CHECK(model);
  return CreateNeuralResidualEchoEstimator(model, op_resolver);
}

}  // namespace webrtc
