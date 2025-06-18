/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef RTC_BASE_EXPERIMENTS_CREATE_FIELD_TRIALS_FROM_COMMAND_LINE_H_
#define RTC_BASE_EXPERIMENTS_CREATE_FIELD_TRIALS_FROM_COMMAND_LINE_H_

#include <memory>

#include "absl/base/nullability.h"
#include "api/field_trials.h"

namespace webrtc {

// Creates field trials from command line flag --force_fieldtrials
// Crashes if command line flag is not a valid field trial string.
//
// The intention of this function is to be the default source of field trials
// in tests and tools.
//
// The two functions below differ only in the return type, but not in behavior.
FieldTrials FieldTrialsFromCommandLine();
absl_nonnull std::unique_ptr<FieldTrials> CreateFieldTrialsFromCommandLine();

}  // namespace webrtc

#endif  // RTC_BASE_EXPERIMENTS_CREATE_FIELD_TRIALS_FROM_COMMAND_LINE_H_
