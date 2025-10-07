/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_AUDIO_NEURAL_RESIDUAL_ECHO_ESTIMATOR_CREATOR_H_
#define API_AUDIO_NEURAL_RESIDUAL_ECHO_ESTIMATOR_CREATOR_H_

#include <memory>

#include "absl/base/nullability.h"
#include "absl/strings/string_view.h"
#include "api/audio/neural_residual_echo_estimator.h"
<<<<<<< PATCH SET (b7d8dc027dc9835495bed06df3298b303087543d snap: let dcsctp generate a connection token)

namespace tflite {
class OpResolver;
}  // namespace tflite

namespace webrtc {

// Returns an instance of the WebRTC implementation of a residual echo detector.
// Returns nullptr if unable to read the file or initialize a model from the
// file contents.
//
// Beware: This is an experimental API and may change without notice.
||||||| BASE      (ebf69f04b24b01cb267418143a0e0de987102b2a snap: wire up SDP generation and parsing)
=======
#include "rtc_base/system/rtc_export.h"

namespace tflite {
class OpResolver;
}  // namespace tflite

namespace webrtc {

// Returns an instance of the WebRTC implementation of a residual echo detector.
// Returns nullptr if unable to read the file or initialize a model from the
// file contents.
//
// Beware: This is an experimental API and may change without notice.
RTC_EXPORT
>>>>>>> BASE      (3a2bd6e66aeb273715792efd0bbfd2430323c4f8 Add EncoderSpeedExperiment field trial helper class.)
absl_nullable std::unique_ptr<NeuralResidualEchoEstimator>
CreateNeuralResidualEchoEstimator(absl::string_view tflite_model_path,
                                  const tflite::OpResolver* absl_nonnull
                                      op_resolver);

}  // namespace webrtc

#endif  // API_AUDIO_NEURAL_RESIDUAL_ECHO_ESTIMATOR_CREATOR_H_
