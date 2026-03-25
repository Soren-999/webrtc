/*
 * Copyright 2026 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#include "video/corruption_detection/evaluation/h26x_ffmpeg_decoder.h"

#include <cstdlib>
#include <string>
#include <utility>

#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/rtc_error.h"
#include "api/sequence_checker.h"
#include "rtc_base/checks.h"
#include "rtc_base/strings/string_builder.h"
#include "test/gtest.h"
#include "test/testsupport/file_utils.h"
#include "video/corruption_detection/evaluation/utils.h"

namespace webrtc {
namespace {

using ::webrtc::test::FileExists;
using ::webrtc::test::RemoveFile;

// Returns a unique file path where the created decoded clip can be stored.
std::string CreateY4mDecodedFilePath(absl::string_view encoded_file_path) {
  StringBuilder file_name;
  file_name << GetFileNameFromPath(encoded_file_path) << ".y4m";
  return test::JoinFilename(testing::TempDir(), file_name.str());
}

}  // namespace

H26xFfmpegDecoder::H26xFfmpegDecoder()
    : H26xFfmpegDecoder([](absl::string_view command_input) {
        static_cast<void>(std::system(std::string(command_input).c_str()));
        return RTCError(RTCErrorType::NONE);
      }) {}

H26xFfmpegDecoder::H26xFfmpegDecoder(
    absl::AnyInvocable<RTCError(absl::string_view)>(execute_command_callback))
    : execute_command_callback_(std::move(execute_command_callback)) {}

H26xFfmpegDecoder::~H26xFfmpegDecoder() {
  RTC_DCHECK_RUN_ON(&sequence_checker_);

  // Delete the decoded file if it exists (user might have already deleted
  // it even if this is discouraged).
  if (FileExists(decoded_file_path_)) {
    EXPECT_TRUE(RemoveFile(decoded_file_path_))
        << "The decoded file was not deleted.";
  }
}

RTCErrorOr<std::string> H26xFfmpegDecoder::Decode(
    absl::string_view encoded_file_path) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);

  // It is hard to estimate the size of the command, so we use `StringBuilder`
  // (which allows dynamic resizing) instead of `SimpleStringBuilder`.
  StringBuilder decode_command;

  // Initialize FFmpeg command.
  //  -nostats: Disable printing of encoding progress/statistics.
  //  -nostdin: Disable interaction on standard input.
  //  -hide_banner: Suppress printing banner.
  //  -loglevel panic: Only show fatal errors which could lead the process to
  //    crash, such as an assertion failure.
  decode_command << "ffmpeg -nostats -nostdin -hide_banner -loglevel panic ";

  // Specify the input file.
  if (!FileExists(encoded_file_path)) {
    StringBuilder error_msg;
    error_msg << "Could not find clip " << encoded_file_path;
    return RTCError(RTCErrorType::INVALID_PARAMETER, error_msg.str());
  }
  decode_command << "-i " << encoded_file_path;

  // Decode to YUV420p format.
  decode_command << " -pix_fmt yuv420p ";

  // Unique output name for the decoded file.
  decoded_file_path_ = CreateY4mDecodedFilePath(encoded_file_path);
  if (FileExists(decoded_file_path_)) {
    StringBuilder error_msg;
    error_msg << "There already exists a file at " << decoded_file_path_
              << ". Delete and re-run.";
    return RTCError(RTCErrorType::INVALID_STATE, error_msg.str());
  }
  decode_command << decoded_file_path_;

  RTCError status = execute_command_callback_(decode_command.str());
  if (!status.ok()) {
    // The crash can happen before or after the decoded file has been created.
    // If it has been created, we should delete it.
    if (FileExists(decoded_file_path_)) {
      RTC_CHECK(RemoveFile(decoded_file_path_));
    }
    return RTCError(RTCErrorType::INTERNAL_ERROR, status.message());
  }
  return decoded_file_path_;
}

}  // namespace webrtc
