/*
 * Copyright 2026 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_CORRUPTION_DETECTION_EVALUATION_H26X_FFMPEG_ENCODER_H_
#define VIDEO_CORRUPTION_DETECTION_EVALUATION_H26X_FFMPEG_ENCODER_H_

#include <memory>
#include <optional>
#include <string>

#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/rtc_error.h"
#include "api/sequence_checker.h"
#include "api/units/data_rate.h"
#include "api/video/video_codec_type.h"
#include "rtc_base/system/no_unique_address.h"
#include "rtc_base/thread_annotations.h"
#include "video/corruption_detection/evaluation/file_based_encoder_with_ivf_transform.h"
#include "video/corruption_detection/evaluation/test_clip.h"
#include "video/corruption_detection/evaluation/utils.h"

namespace webrtc {

struct H26xFfmpegEncoderOptions {
  VideoCodecType type;
  std::optional<GpuType> gpu_type;
  std::optional<int> num_frames_to_encode;
};

// Encodes the given `clip` using FFmpeg. It encodes the clip in real-time mode
// using software libx26x.
//
// The user cannot access the frames of the encoded video through this class.
// The encoded video can be accessed by the path returned by `Encode`. The
// encoded video is in raw byte H26x format, to convert it to IVF format, use
// `TransformToIvf`.
//
// The reason for creating a raw byte H26x file and then converting it to IVF is
// because FFMpeg cannot mux the H264 and H265 encoded data to an IVF file
// directly. For more details, see
// https://lists.ffmpeg.org/pipermail/ffmpeg-devel/2018-September/234655.html.
//
// User needs to provide a callback to execute the FFmpeg command. The `Encode`
// method will compose the required FFmpeg command and call the callback with
// the composed command. Then it is up to the user how the command is going to
// be executed.
//
// TODO: bugs.webrtc.org/358039777 - Add support for GPU:s. The `gpu_type`
// parameter has already been added for this reason. However, right now it is
// not used, and can only be set to `std::nullopt`.
class H26xFfmpegEncoder : public FileBasedEncoderWithIvfTransform {
 public:
  H26xFfmpegEncoder(
      const H26xFfmpegEncoderOptions& options,
      absl::AnyInvocable<RTCError(absl::string_view)> execute_command_callback);

  // Temporary encoded video files will be deleted on destruction of this class,
  // if they exist. However, it is recommended to let the destructor delete the
  // files, instead of doing it manually.
  ~H26xFfmpegEncoder() override;

  // Composes the FFmpeg command which can encode the given `clip` with the
  // given `bitrate` in real-time mode using software libx26x. After composing
  // the command, it calls the `execute_command_callback`. If the command is
  // executed successfully, it returns the path to the encoded file.
  RTCErrorOr<std::string> Encode(const TestClip& clip,
                                 DataRate bitrate) override;

  RTCErrorOr<std::string> TransformToIvf() override;

  VideoCodecType GetCodec() const override {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    return type_;
  }

 private:
  RTC_NO_UNIQUE_ADDRESS SequenceChecker sequence_checker_;

  const VideoCodecType type_;
  const std::optional<GpuType> gpu_type_;
  const std::optional<int> num_frames_to_encode_;
  // The path to the encoded file in raw byte H26x format.
  std::string encoded_file_path_ RTC_GUARDED_BY(sequence_checker_);
  // The path to the encoded file in IVF format.
  std::string encoded_ivf_file_path_ RTC_GUARDED_BY(sequence_checker_);

  // Takes the composed FFmpeg command as input and uses it as described by the
  // user. It should return a status indicating if the command was used
  // successfully or not.
  absl::AnyInvocable<RTCError(absl::string_view)> execute_command_callback_
      RTC_GUARDED_BY(sequence_checker_);

  std::unique_ptr<TestClip> clip_ RTC_GUARDED_BY(sequence_checker_);
};

}  // namespace webrtc

#endif  // VIDEO_CORRUPTION_DETECTION_EVALUATION_H26X_FFMPEG_ENCODER_H_
