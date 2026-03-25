/*
 * Copyright 2026 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_CORRUPTION_DETECTION_EVALUATION_H26X_FFMPEG_DECODER_H_
#define VIDEO_CORRUPTION_DETECTION_EVALUATION_H26X_FFMPEG_DECODER_H_

#include <string>

#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/rtc_error.h"
#include "api/sequence_checker.h"
#include "rtc_base/system/no_unique_address.h"
#include "rtc_base/thread_annotations.h"
#include "video/corruption_detection/evaluation/file_based_decoder.h"

namespace webrtc {

// Decodes the encoded video at `encoded_file_path` using FFmpeg if possible.
//
// The user cannot access the frames of the decoded video through this class.
// However, the decoded video can be accessed by the returned path of `Decode`
// (if successful) as long as the `H26xFfmpegDecoder` instance is alive.
//
// User can provide a callback on how to they want to execute the FFmpeg command
// composed by the `Decode` method. If not provided, the default implementation
// will be called which is simply to execute the command with std::system().
class H26xFfmpegDecoder : public FileBasedDecoder {
 public:
  H26xFfmpegDecoder();
  explicit H26xFfmpegDecoder(absl::AnyInvocable<RTCError(absl::string_view)>(
      execute_command_callback));

  // Decoded video file will be deleted on destruction of this class, if it
  // hasn't been deleted by the user already.
  ~H26xFfmpegDecoder() override;

  // Composes an FFmpeg command which can decode the given encoded file at
  // `encoded_file_path`. After composing the command, it calls the
  // `execute_command_callback`.
  RTCErrorOr<std::string> Decode(absl::string_view encoded_file_path) override;

 private:
  RTC_NO_UNIQUE_ADDRESS SequenceChecker sequence_checker_;

  std::string decoded_file_path_ RTC_GUARDED_BY(sequence_checker_);

  // Takes the composed FFmpeg command as input and uses it as described by the
  // user. It should return a status indicating if the command was used
  // successfully or not.
  absl::AnyInvocable<RTCError(absl::string_view)> execute_command_callback_
      RTC_GUARDED_BY(sequence_checker_);
};

}  // namespace webrtc

#endif  // VIDEO_CORRUPTION_DETECTION_EVALUATION_H26X_FFMPEG_DECODER_H_
