/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#ifndef RTC_BASE_EXPERIMENTS_FIELD_TRIALS_COMMAND_LINE_FLAG_H_
#define RTC_BASE_EXPERIMENTS_FIELD_TRIALS_COMMAND_LINE_FLAG_H_

#include <string>

#include "absl/flags/declare.h"

ABSL_DECLARE_FLAG(std::string, force_fieldtrials);

#endif  // RTC_BASE_EXPERIMENTS_FIELD_TRIALS_COMMAND_LINE_FLAG_H_
