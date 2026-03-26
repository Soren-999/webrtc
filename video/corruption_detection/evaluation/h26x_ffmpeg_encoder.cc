/*
 * Copyright 2026 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#include "video/corruption_detection/evaluation/h26x_ffmpeg_encoder.h"

#include <cstdlib>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "absl/functional/any_invocable.h"
#include "absl/strings/string_view.h"
#include "api/rtc_error.h"
#include "api/sequence_checker.h"
#include "api/units/data_rate.h"
#include "api/video/video_codec_type.h"
#include "api/video_codecs/video_codec.h"
#include "rtc_base/checks.h"
#include "rtc_base/strings/string_builder.h"
#include "test/gtest.h"
#include "test/testsupport/file_utils.h"
#include "video/corruption_detection/evaluation/create_ivf_file_from_frames.h"
#include "video/corruption_detection/evaluation/test_clip.h"
#include "video/corruption_detection/evaluation/utils.h"

namespace webrtc {
namespace {

using ::testing::TempDir;
using ::webrtc::test::FileExists;
using ::webrtc::test::GetFileSize;
using ::webrtc::test::JoinFilename;
using ::webrtc::test::RemoveFile;

// Returns the name of the FFmpeg codec that corresponds to the given `type` and
// `gpu_type`.
absl::string_view CodecFormatToFfmpegName(VideoCodecType type,
                                          std::optional<GpuType> gpu_type) {
  if (!gpu_type.has_value()) {
    // Use software encoder.
    switch (type) {
      case VideoCodecType::kVideoCodecH264:
        return "libx264";
      case VideoCodecType::kVideoCodecH265:
        return "libx265";
      default:
        RTC_FATAL() << "Codec type " << CodecTypeToPayloadString(type)
                    << " is not supported.";
    }
  } else {
    // TODO: bugs.webrtc.org/358039777 - Add support for GPU:s.
    RTC_FATAL() << "Hardware encoders for H264 and H265 is currently not "
                   "supported.";
  }
}

std::string CodecFormatToFileEnding(VideoCodecType type) {
  switch (type) {
    case VideoCodecType::kVideoCodecH264:
      return ".264";
    case VideoCodecType::kVideoCodecH265:
      return ".265";
    default:
      RTC_FATAL() << "Codec type " << CodecTypeToPayloadString(type)
                  << " is not supported.";
  }
}

// Returns a unique file path where the temporarily created encoded file can be
// stored. This path is inside the temp folder. It uses the name of the clip as
// prefix combined with the `codec_name` and the `bitrate`.
std::string CreateEncodedFilePath(const TestClip& clip,
                                  VideoCodecType codec_type,
                                  DataRate bitrate) {
  StringBuilder file_name;
  file_name << GetFileNameFromPath(clip.clip_path()) << "_"
            << CodecTypeToPayloadString(codec_type) << "_" << bitrate.kbps()
            << CodecFormatToFileEnding(codec_type);

  StringBuilder encoded_file_path;
  encoded_file_path << JoinFilename(TempDir(), file_name.str());
  return encoded_file_path.str();
}

}  // namespace

H26xFfmpegEncoder::H26xFfmpegEncoder(
    const H26xFfmpegEncoderOptions& options,
    absl::AnyInvocable<RTCError(absl::string_view)> execute_command_callback)
    : type_(options.type),
      gpu_type_(options.gpu_type),
      num_frames_to_encode_(options.num_frames_to_encode),
      execute_command_callback_(std::move(execute_command_callback)) {
  RTC_CHECK(type_ == VideoCodecType::kVideoCodecH264 ||
            type_ == VideoCodecType::kVideoCodecH265)
      << "Codec type " << CodecTypeToPayloadString(type_)
      << " is not supported in this class. Use another encoder class.";
}

H26xFfmpegEncoder::~H26xFfmpegEncoder() {
  // Delete the encoded files if they exist (user might have already deleted
  // them even if this is discouraged).
  if (FileExists(encoded_file_path_)) {
    RemoveFile(encoded_file_path_);
  }
  RTC_CHECK(!FileExists(encoded_file_path_))
      << "The encoded file was not deleted.";

  if (FileExists(encoded_ivf_file_path_)) {
    RemoveFile(encoded_ivf_file_path_);
  }
  RTC_CHECK(!FileExists(encoded_ivf_file_path_))
      << "The encoded IVF file was not deleted.";
}

RTCErrorOr<std::string> H26xFfmpegEncoder::Encode(const TestClip& clip,
                                                  DataRate bitrate) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);

  if (clip_ == nullptr) {
    clip_ = std::make_unique<TestClip>(clip);
  }

  // It is hard to estimate the size of the command, so we use `StringBuilder`
  // (which allows dynamic resizing) instead of `SimpleStringBuilder`.
  StringBuilder command_encode;

  // Initialize FFmpeg command.
  //  -nostats: Disable printing of encoding progress/statistics.
  //  -nostdin: Disable interaction on standard input.
  //  -hide_banner: Suppress printing banner.
  //  -loglevel panic: Only show fatal errors which could lead the process to
  //    crash, such as an assertion failure.
  command_encode << "ffmpeg -nostats -nostdin -hide_banner -loglevel panic ";

  // If the clip is in yuv format, the input dimensions and framerate needs to
  // be specified.
  if (clip_->is_yuv()) {
    command_encode << "-f rawvideo -s " << clip_->width() << "x"
                   << clip_->height() << " -r " << clip_->framerate()
                   << " -pix_fmt yuv420p ";
  }

  // Specify the input file.
  absl::string_view input_file_path = clip_->clip_path();
  RTC_CHECK(FileExists(input_file_path))
      << "Could not find clip " << input_file_path;
  RTC_CHECK_GT(GetFileSize(input_file_path), 0)
      << "File " << input_file_path << " is empty.";
  command_encode << "-i " << input_file_path;

  if (num_frames_to_encode_.has_value()) {
    command_encode << " -vframes " << *num_frames_to_encode_;
  }

  absl::string_view codec_name = CodecFormatToFfmpegName(type_, gpu_type_);
  RTC_CHECK(!codec_name.empty());
  command_encode << " -c:v " << codec_name;
  // Realtime encoding for libx264 and libx265.
  // Figure out if anything else is needed as well.
  command_encode << " -preset ultrafast -tune zerolatency";

  command_encode << " -b:v " << bitrate.kbps() << "k ";

  // Unique output name for the encoded file.
  encoded_file_path_ = CreateEncodedFilePath(*clip_, type_, bitrate);
  RTC_CHECK(!FileExists(encoded_file_path_))
      << "There already exists a file at " << encoded_file_path_
      << ". Delete and re-run.";
  command_encode << encoded_file_path_;

  RTCError status = execute_command_callback_(command_encode.str());
  if (!status.ok()) {
    // The file can be created before or after the failure.
    if (FileExists(encoded_file_path_)) {
      RemoveFile(encoded_file_path_);
    }
    RTC_CHECK(!FileExists(encoded_file_path_));
    return RTCError(RTCErrorType::INTERNAL_ERROR, status.message());
  }
  return encoded_file_path_;
}

RTCErrorOr<std::string> H26xFfmpegEncoder::TransformToIvf() {
  RTC_DCHECK_RUN_ON(&sequence_checker_);

  StringBuilder frame_name;
  std::string prefix = "frm-";
  frame_name << prefix << "%06d" << CodecFormatToFileEnding(type_);

  // Create a temporary folder where each frame in `encoded_file_path_` is
  // stored as a separate file.
  std::string unique_temp_folder =
      JoinFilename(TempDir(), GetFileNameFromPath(encoded_file_path_));
  EXPECT_TRUE(test::CreateDir(unique_temp_folder));

  StringBuilder command;
  // Separate the frames from `encoded_file_path_` and store them in the
  // temporary folder as separate files.
  command << "ffmpeg -nostats -nostdin -hide_banner -loglevel panic ";
  command << "-i " << encoded_file_path_ << " -c copy -f image2 ";
  command << JoinFilename(unique_temp_folder, frame_name.str());
  std::system(command.str().c_str());

  // Read each frame in the temporary folder and create an IVF file from them.
  FramePaths frame_paths = {.path_to_folder = unique_temp_folder,
                            .prefix = prefix,
                            .suffix = CodecFormatToFileEnding(type_)};
  StringBuilder file_path;
  file_path << JoinFilename(TempDir(), GetFileNameFromPath(encoded_file_path_))
            << ".ivf";
  CreateIvfFileFromFrames(type_, *clip_, frame_paths, file_path.str());

  // Delete the temporary folder where the frames are stored.
  test::RemoveNonEmptyDir(unique_temp_folder);

  encoded_ivf_file_path_ = file_path.str();
  return encoded_ivf_file_path_;
}

}  // namespace webrtc
