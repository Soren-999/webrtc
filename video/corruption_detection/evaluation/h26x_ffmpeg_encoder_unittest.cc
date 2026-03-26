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
#include <string>

#include "absl/strings/string_view.h"
#include "api/rtc_error.h"
#include "api/units/data_rate.h"
#include "api/video/video_codec_type.h"
#include "api/video_codecs/video_codec.h"
#include "modules/video_coding/utility/ivf_file_reader.h"
#include "rtc_base/strings/string_builder.h"
#include "rtc_base/system/file_wrapper.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/testsupport/file_utils.h"
#include "test/testsupport/file_utils_override.h"
#include "video/corruption_detection/evaluation/test_clip.h"

namespace webrtc {
namespace {

using ::testing::_;
using ::testing::HasSubstr;
using ::testing::NotNull;
using ::webrtc::test::FileExists;

constexpr absl::string_view kFilenameYuv = "ConferenceMotion_1280_720_50";
constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr int kFramerate = 25;
constexpr VideoCodecMode kCodecMode = VideoCodecMode::kRealtimeVideo;
constexpr DataRate kBitrate =
    DataRate::BitsPerSec(kWidth * kHeight * kFramerate * 0.1);

constexpr int kNumFramesToEncode = 10;

std::string GetY4mFilePath() {
  std::optional<std::string> root = test::internal::ProjectRootPath();
  const std::string path_with_respect_to_root =
      "video/corruption_detection/evaluation/resources/test_video.y4m";
  if (root.has_value()) {
    return test::JoinFilename(*root, path_with_respect_to_root);
  }
  RTC_FATAL() << "File " << path_with_respect_to_root << " could not be found.";
}

std::string GetCommandFromFfmpegEncoder(
    const TestClip& test_clip,
    const H26xFfmpegEncoderOptions& options) {
  std::string command_from_ffmpeg_encoder;
  H26xFfmpegEncoder h26x_encoder(options, [&](absl::string_view command_input) {
    // Get the command from FFmpeg. I.e. don't do
    // any encoding or execution.
    command_from_ffmpeg_encoder = command_input;
    return RTCError(RTCErrorType::NONE);
  });

  EXPECT_TRUE(h26x_encoder.Encode(test_clip, kBitrate).ok());
  return command_from_ffmpeg_encoder;
}

TEST(H26xFfmpegEncoderTest, OnlyH264AndH265AreSupported) {
  EXPECT_NO_FATAL_FAILURE(
      H26xFfmpegEncoder({.type = VideoCodecType::kVideoCodecH264},
                        /*execute_command_callback=*/nullptr));
  EXPECT_NO_FATAL_FAILURE(
      H26xFfmpegEncoder({.type = VideoCodecType::kVideoCodecH265},
                        /*execute_command_callback=*/nullptr));
  EXPECT_DEATH(H26xFfmpegEncoder({.type = VideoCodecType::kVideoCodecVP8},
                                 /*execute_command_callback=*/nullptr),
               _);
  EXPECT_DEATH(H26xFfmpegEncoder({.type = VideoCodecType::kVideoCodecVP9},
                                 /*execute_command_callback=*/nullptr),
               _);
  EXPECT_DEATH(H26xFfmpegEncoder({.type = VideoCodecType::kVideoCodecAV1},
                                 /*execute_command_callback=*/nullptr),
               _);
}

TEST(H26xFfmpegEncoderTest, ShouldNotOverrideExistingFile) {
  const TestClip test_clip =
      TestClip::CreateY4mClip(GetY4mFilePath(), kCodecMode);

  // Get the path the encoder is expecting to place the encoded video.
  H26xFfmpegEncoder h26x_encoder({.type = VideoCodecType::kVideoCodecH264},
                                 [&](absl::string_view command_input) {
                                   return RTCError(RTCErrorType::NONE);
                                 });
  RTCErrorOr<std::string> encoded_file_path =
      h26x_encoder.Encode(test_clip, kBitrate);
  ASSERT_TRUE(encoded_file_path.ok());

  FileWrapper file = FileWrapper::OpenWriteOnly(encoded_file_path.value());
  ASSERT_TRUE(file.is_open());
  ASSERT_TRUE(file.Write("New Universe.", /*length=*/14));
  ASSERT_TRUE(file.Close());
  ASSERT_TRUE(FileExists(encoded_file_path.value()));

  // Now the encoder will see that there already exists a file at that location
  // and die.
  StringBuilder error_msg;
  error_msg << "There already exists a file at " << encoded_file_path.value();
  EXPECT_DEATH(h26x_encoder.Encode(test_clip, kBitrate), error_msg.str());

  remove(encoded_file_path.value().c_str());
  ASSERT_FALSE(FileExists(encoded_file_path.value()));
}

TEST(H26xFfmpegEncoderTest, Libx264EncodingFromY4mFile) {
  const TestClip kTestClip =
      TestClip::CreateY4mClip(GetY4mFilePath(), kCodecMode);
  std::string command_from_ffmpeg_encoder = GetCommandFromFfmpegEncoder(
      kTestClip, {.type = VideoCodecType::kVideoCodecH264});

  StringBuilder bitrate_kbps;
  bitrate_kbps << "-b:v " << kBitrate.kbps() << "k ";
  StringBuilder input_file_path;
  input_file_path << GetY4mFilePath();
  StringBuilder num_frames_to_encode;
  num_frames_to_encode << " -vframes " << kNumFramesToEncode << " ";
  // Spaces at the beginning and end are intended and important, don't remove
  // them. E.g., "-preset ultrafast -tune zerolatency" is not the same as
  // "-preset ultrafast-tune zerolatency" and will lead to a failure.
  EXPECT_THAT(
      command_from_ffmpeg_encoder,
      AllOf(HasSubstr("ffmpeg"), HasSubstr(" -preset ultrafast "),
            HasSubstr(" -tune zerolatency "), HasSubstr(bitrate_kbps.str()),
            HasSubstr(input_file_path.str()), HasSubstr(" -c:v libx264 "),
            HasSubstr(".264"), Not(HasSubstr(num_frames_to_encode.str()))));
}

TEST(H26xFfmpegEncoderTest, Libx264EncodingFromYuvFile) {
  const TestClip kTestClip = TestClip::CreateYuvClip(
      kFilenameYuv, kWidth, kHeight, kFramerate, kCodecMode);
  std::string command_from_ffmpeg_encoder = GetCommandFromFfmpegEncoder(
      kTestClip, {.type = VideoCodecType::kVideoCodecH264});

  StringBuilder bitrate_kbps;
  bitrate_kbps << "-b:v " << kBitrate.kbps() << "k ";
  StringBuilder input_file_path;
  input_file_path << kFilenameYuv << ".yuv ";
  StringBuilder num_frames_to_encode;
  num_frames_to_encode << " -vframes " << kNumFramesToEncode << " ";
  // Spaces at the beginning and end are intended and important, don't remove
  // them. E.g., "-preset ultrafast -tune zerolatency" is not the same as
  // "-preset ultrafast-tune zerolatency" and will lead to a failure.
  EXPECT_THAT(
      command_from_ffmpeg_encoder,
      AllOf(HasSubstr("ffmpeg "), HasSubstr(" -preset ultrafast "),
            HasSubstr(" -tune zerolatency "), HasSubstr(bitrate_kbps.str()),
            HasSubstr(" -f rawvideo -s 1280x720 -r 25 -pix_fmt yuv420p "),
            HasSubstr(input_file_path.str()), HasSubstr(" -c:v libx264 "),
            HasSubstr(".264"), Not(HasSubstr(num_frames_to_encode.str()))));
}

TEST(H26xFfmpegEncoderTest, Libx265EncodingFromY4mFile) {
  const TestClip kTestClip =
      TestClip::CreateY4mClip(GetY4mFilePath(), kCodecMode);
  std::string command_from_ffmpeg_encoder = GetCommandFromFfmpegEncoder(
      kTestClip, {.type = VideoCodecType::kVideoCodecH265});

  StringBuilder bitrate_kbps;
  bitrate_kbps << "-b:v " << kBitrate.kbps() << "k ";
  StringBuilder input_file_path;
  input_file_path << GetY4mFilePath();
  StringBuilder num_frames_to_encode;
  num_frames_to_encode << " -vframes " << kNumFramesToEncode << " ";
  // Spaces at the beginning and end are intended and important, don't remove
  // them. E.g., "-preset ultrafast -tune zerolatency" is not the same as
  // "-preset ultrafast-tune zerolatency" and will lead to a failure.
  EXPECT_THAT(
      command_from_ffmpeg_encoder,
      AllOf(HasSubstr("ffmpeg"), HasSubstr(" -preset ultrafast "),
            HasSubstr(" -tune zerolatency "), HasSubstr(bitrate_kbps.str()),
            HasSubstr(input_file_path.str()), HasSubstr(" -c:v libx265 "),
            HasSubstr(".265"), Not(HasSubstr(num_frames_to_encode.str()))));
}

TEST(H26xFfmpegEncoderTest, Libx265EncodingFromYuvFile) {
  const TestClip kTestClip = TestClip::CreateYuvClip(
      kFilenameYuv, kWidth, kHeight, kFramerate, kCodecMode);

  std::string command_from_ffmpeg_encoder = GetCommandFromFfmpegEncoder(
      kTestClip, {.type = VideoCodecType::kVideoCodecH265});

  StringBuilder bitrate_kbps;
  bitrate_kbps << "-b:v " << kBitrate.kbps() << "k ";
  StringBuilder input_file_path;
  input_file_path << kFilenameYuv << ".yuv ";
  StringBuilder num_frames_to_encode;
  num_frames_to_encode << " -vframes " << kNumFramesToEncode << " ";
  // Spaces at the beginning and end are intended and important, don't remove
  // them. E.g., "-preset ultrafast -tune zerolatency" is not the same as
  // "-preset ultrafast-tune zerolatency" and will lead to a failure.
  EXPECT_THAT(
      command_from_ffmpeg_encoder,
      AllOf(HasSubstr("ffmpeg "), HasSubstr(" -preset ultrafast "),
            HasSubstr(" -tune zerolatency "), HasSubstr(bitrate_kbps.str()),
            HasSubstr(" -f rawvideo -s 1280x720 -r 25 -pix_fmt yuv420p "),
            HasSubstr(input_file_path.str()), HasSubstr(" -c:v libx265 "),
            HasSubstr(".265"), Not(HasSubstr(num_frames_to_encode.str()))));
}

TEST(H26xFfmpegEncoderTest, NumFramesToEncodeSpecified) {
  const TestClip kTestClip =
      TestClip::CreateY4mClip(GetY4mFilePath(), kCodecMode);
  std::string command_from_ffmpeg_encoder = GetCommandFromFfmpegEncoder(
      kTestClip, {.type = VideoCodecType::kVideoCodecH264,
                  .num_frames_to_encode = kNumFramesToEncode});

  StringBuilder bitrate_kbps;
  bitrate_kbps << "-b:v " << kBitrate.kbps() << "k ";
  StringBuilder input_file_path;
  input_file_path << GetY4mFilePath();
  StringBuilder num_frames_to_encode;
  num_frames_to_encode << " -vframes " << kNumFramesToEncode << " ";
  // Spaces at the beginning and end are intended and important, don't remove
  // them. E.g., "-preset ultrafast -tune zerolatency" is not the same as
  // "-preset ultrafast-tune zerolatency" and will lead to a failure.
  EXPECT_THAT(
      command_from_ffmpeg_encoder,
      AllOf(HasSubstr("ffmpeg"), HasSubstr(" -preset ultrafast "),
            HasSubstr(" -tune zerolatency "), HasSubstr(bitrate_kbps.str()),
            HasSubstr(input_file_path.str()), HasSubstr(" -c:v libx264 "),
            HasSubstr(".264"), HasSubstr(num_frames_to_encode.str())));
}

// Cannot be tested on cloud because FFmpeg is not available. Please test this
// on local machine before submitting changes.
TEST(H26xFfmpegEncoderTest, DISABLED_ActualLibx264SoftwareEncoding) {
  const TestClip kTestClip =
      TestClip::CreateY4mClip(GetY4mFilePath(), kCodecMode);
  H26xFfmpegEncoder h26x_encoder(
      {.type = VideoCodecType::kVideoCodecH264},
      [&](absl::string_view command_input) {
        std::system(std::string(command_input).c_str());
        return RTCError(RTCErrorType::NONE);
      });

  RTCErrorOr<std::string> encoded_file_path =
      h26x_encoder.Encode(kTestClip, kBitrate);
  EXPECT_TRUE(encoded_file_path.ok());
  EXPECT_TRUE(FileExists(encoded_file_path.value()));
  EXPECT_GT(test::GetFileSize(encoded_file_path.value()), size_t(0));
}

TEST(H26xFfmpegEncoderTest, DISABLED_ActualLibx265SoftwareEncoding) {
  const TestClip kTestClip =
      TestClip::CreateY4mClip(GetY4mFilePath(), kCodecMode);
  H26xFfmpegEncoder h26x_encoder(
      {.type = VideoCodecType::kVideoCodecH265},
      [&](absl::string_view command_input) {
        std::system(std::string(command_input).c_str());
        return RTCError(RTCErrorType::NONE);
      });

  RTCErrorOr<std::string> encoded_file_path =
      h26x_encoder.Encode(kTestClip, kBitrate);
  EXPECT_TRUE(encoded_file_path.ok());
  EXPECT_TRUE(FileExists(encoded_file_path.value()));
  EXPECT_GT(test::GetFileSize(encoded_file_path.value()), size_t(0));
}

TEST(H26xFfmpegEncoderTest, DISABLED_TransformToIvf) {
  const TestClip kTestClip =
      TestClip::CreateY4mClip(GetY4mFilePath(), kCodecMode);

  constexpr size_t kIvfFrameHeaderSize = 12;
  constexpr size_t kIvfFileHeaderSize = 32;
  // The very small header in Y4M will not affect the number of frames when the
  // width and height are 1280x720, since we cast it to int.
  const size_t kNumFramesInTestClip =
      test::GetFileSize(GetY4mFilePath()) /
      (kTestClip.width() * kTestClip.height() * 3 / 2);
  const int kExpectedIncreasInSizeOfIvfFile =
      kIvfFileHeaderSize + kIvfFrameHeaderSize * kNumFramesInTestClip;

  // Use std::system to execute the FFmpeg command and create a raw byte H264
  // encoded video.
  H26xFfmpegEncoder h26x_encoder(
      {.type = VideoCodecType::kVideoCodecH264},
      [&](absl::string_view command_input) {
        std::system(std::string(command_input).c_str());
        return RTCError(RTCErrorType::NONE);
      });

  RTCErrorOr<std::string> encoded_file_path =
      h26x_encoder.Encode(kTestClip, kBitrate);
  ASSERT_TRUE(encoded_file_path.ok());
  ASSERT_TRUE(FileExists(encoded_file_path.value()));
  RTCErrorOr<std::string> transformed_file_path = h26x_encoder.TransformToIvf();
  ASSERT_TRUE(transformed_file_path.ok());
  std::string ivf_file_path = transformed_file_path.value();
  EXPECT_TRUE(FileExists(ivf_file_path));
  EXPECT_EQ(test::GetFileSize(ivf_file_path),
            test::GetFileSize(encoded_file_path.value()) +
                kExpectedIncreasInSizeOfIvfFile);
}

TEST(H26xFfmpegEncoderTest, DISABLED_EncodingWithNumFramesToEncodeSpecified) {
  const TestClip kTestClip =
      TestClip::CreateY4mClip(GetY4mFilePath(), kCodecMode);

  H26xFfmpegEncoder h26x_encoder(
      {.type = VideoCodecType::kVideoCodecH265,
       .num_frames_to_encode = kNumFramesToEncode},
      [&](absl::string_view command_input) {
        std::system(std::string(command_input).c_str());
        return RTCError(RTCErrorType::NONE);
      });

  RTCErrorOr<std::string> encoded_file_path =
      h26x_encoder.Encode(kTestClip, kBitrate);
  ASSERT_TRUE(encoded_file_path.ok());
  ASSERT_TRUE(FileExists(encoded_file_path.value()));
  RTCErrorOr<std::string> transformed_file_path = h26x_encoder.TransformToIvf();
  ASSERT_TRUE(transformed_file_path.ok());
  std::string ivf_file_path = transformed_file_path.value();
  ASSERT_TRUE(FileExists(ivf_file_path));

  std::unique_ptr<IvfFileReader> ivf_reader =
      IvfFileReader::Create(FileWrapper::OpenReadOnly(ivf_file_path));
  ASSERT_THAT(ivf_reader, NotNull());

  EXPECT_EQ(ivf_reader->GetFramesCount(), size_t(kNumFramesToEncode));
}

TEST(H26xFfmpegEncoderTest,
     DISABLED_WhenNumFramesToEncodeIsMoreThantotalFramesEncodeAllFrames) {
  const TestClip kTestClip =
      TestClip::CreateY4mClip(GetY4mFilePath(), kCodecMode);

  // The video has 10 frames.
  const int num_frames_in_test_clip = 10;
  // Choose a number that is more than that.
  const int num_frames_to_encode_more_than_total_frames = 15;

  H26xFfmpegEncoder h26x_encoder(
      {.type = VideoCodecType::kVideoCodecH265,
       .num_frames_to_encode = num_frames_to_encode_more_than_total_frames},
      [&](absl::string_view command_input) {
        std::system(std::string(command_input).c_str());
        return RTCError(RTCErrorType::NONE);
      });

  RTCErrorOr<std::string> encoded_file_path =
      h26x_encoder.Encode(kTestClip, kBitrate);
  ASSERT_TRUE(encoded_file_path.ok());
  ASSERT_TRUE(FileExists(encoded_file_path.value()));
  RTCErrorOr<std::string> transformed_file_path = h26x_encoder.TransformToIvf();
  ASSERT_TRUE(transformed_file_path.ok());
  std::string ivf_file_path = transformed_file_path.value();
  ASSERT_TRUE(FileExists(ivf_file_path));

  std::unique_ptr<IvfFileReader> ivf_reader =
      IvfFileReader::Create(FileWrapper::OpenReadOnly(ivf_file_path));
  ASSERT_THAT(ivf_reader, NotNull());
  EXPECT_EQ(ivf_reader->GetFramesCount(), size_t(num_frames_in_test_clip))
      << "Should have encoded only " << num_frames_in_test_clip << " frames.";
}

}  // namespace
}  // namespace webrtc
