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

#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <string>

#include "absl/strings/string_view.h"
#include "api/array_view.h"
#include "api/rtc_error.h"
#include "api/video/video_codec_type.h"
#include "rtc_base/strings/string_builder.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/testsupport/file_utils.h"
#include "video/corruption_detection/evaluation/utils.h"

namespace webrtc {
namespace {

using ::testing::HasSubstr;
using ::testing::TempDir;
using ::testing::TestWithParam;
using ::testing::Values;
using ::webrtc::test::FileExists;
using ::webrtc::test::GetFileSize;
using ::webrtc::test::JoinFilename;
using ::webrtc::test::RemoveFile;

constexpr int kWidth = 16;
constexpr int kHeight = 16;

class H26xFfmpegDecoderTest : public TestWithParam<VideoCodecType> {
 protected:
  H26xFfmpegDecoderTest()
      : h26x_filepath_(JoinFilename(
            TempDir(),
            GetParam() == kVideoCodecH264 ? "file.264" : "file.265")) {}

  ~H26xFfmpegDecoderTest() {
    RemoveFile(h26x_filepath_);
    EXPECT_FALSE(FileExists(h26x_filepath_));
  }

  void SetUp() override { WriteDataToFile(); }

  void WriteDataToFile() {
    EXPECT_EQ(GetFileSize(h26x_filepath_), size_t(0));
    std::ofstream file(h26x_filepath_, std::ios::binary);
    EXPECT_TRUE(file);
    ArrayView<const uint8_t> data =
        GetParam() == kVideoCodecH264 ? OneFrameH264Data() : OneFrameH265Data();
    file.write(reinterpret_cast<const char*>(data.data()), data.size());
    file.close();
    EXPECT_EQ(GetFileSize(h26x_filepath_), data.size());
  }

  const std::string h26x_filepath_;
};

INSTANTIATE_TEST_SUITE_P(H26xFfmpegDecoderTest,
                         H26xFfmpegDecoderTest,
                         Values(kVideoCodecH264, kVideoCodecH265));

TEST_P(H26xFfmpegDecoderTest, EncodedFileDoesNotExist) {
  H26xFfmpegDecoder h26x_decoder([&](absl::string_view command_input) {
    return RTCError(RTCErrorType::NONE);
  });
  EXPECT_EQ(h26x_decoder.Decode("non_existing_file").error().type(),
            RTCErrorType::INVALID_PARAMETER);
}

TEST_P(H26xFfmpegDecoderTest, SuccessfulDecodeCommand) {
  std::string command_from_ffmpeg_decoder;
  H26xFfmpegDecoder h26x_decoder([&](absl::string_view command_input) {
    // Get the command from FFmpeg. I.e. don't do any decoding or execution.
    command_from_ffmpeg_decoder = command_input;
    return RTCError(RTCErrorType::NONE);
  });
  RTCErrorOr<std::string> decoded_file_path =
      h26x_decoder.Decode(h26x_filepath_);
  ASSERT_TRUE(decoded_file_path.ok());

  StringBuilder input_file;
  input_file << " -i " << h26x_filepath_;
  EXPECT_THAT(command_from_ffmpeg_decoder,
              AllOf(HasSubstr("ffmpeg"), HasSubstr(input_file.str()),
                    HasSubstr(" -pix_fmt yuv420p "),
                    HasSubstr(decoded_file_path.value())));
  EXPECT_THAT(decoded_file_path.value(), HasSubstr(".y4m"));
}

TEST_P(H26xFfmpegDecoderTest, DecoderFailureIsPropagated) {
  H26xFfmpegDecoder h26x_decoder([&](absl::string_view command_input) {
    return RTCError(RTCErrorType::INTERNAL_ERROR, "Internal error.");
  });
  EXPECT_EQ(h26x_decoder.Decode(h26x_filepath_).error().type(),
            RTCErrorType::INTERNAL_ERROR);
}

// Cannot be tested on cloud because FFMpeg is not available. Please test this
// on local machine before submitting changes.
TEST_P(H26xFfmpegDecoderTest, DISABLED_SuccessfulDecode) {
  H26xFfmpegDecoder h26x_decoder;
  RTCErrorOr<std::string> decoded_file_path =
      h26x_decoder.Decode(h26x_filepath_);
  ASSERT_TRUE(decoded_file_path.ok());

  // Expected to get a YUV420p file. `GT` because the file should be in Y4M and
  // it has a header.
  EXPECT_GT(GetFileSize(decoded_file_path.value()),
            size_t(kWidth * kHeight * 3 / 2));
}

}  // namespace
}  // namespace webrtc
