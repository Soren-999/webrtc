/*
 * Copyright 2026 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#include "video/corruption_detection/evaluation/create_ivf_file_from_frames.h"

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "absl/strings/string_view.h"
#include "api/array_view.h"
#include "api/video/encoded_image.h"
#include "api/video/video_codec_type.h"
#include "api/video_codecs/video_codec.h"
#include "modules/video_coding/utility/ivf_file_reader.h"
#include "rtc_base/checks.h"
#include "rtc_base/crypto_random.h"
#include "rtc_base/strings/string_builder.h"
#include "rtc_base/system/file_wrapper.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/testsupport/file_utils.h"
#include "video/corruption_detection/evaluation/test_clip.h"
#include "video/corruption_detection/evaluation/utils.h"

namespace webrtc {
namespace {

using ::testing::ElementsAreArray;
using ::testing::TestWithParam;
using ::testing::Values;

constexpr int kWidth = 1280;
constexpr int kHeight = 720;
constexpr absl::string_view kPrefix = "frm-";

std::vector<uint8_t> Frame1Data() {
  return {0x10, 0x20, 0x40, 0x80};
}

std::vector<uint8_t> Frame2Data() {
  return {0x11, 0x21, 0x41, 0x81};
}

class CreateIvfFileFromFramesTest : public TestWithParam<VideoCodecType> {
 protected:
  CreateIvfFileFromFramesTest() : codec_type_(GetParam()) {
    EXPECT_TRUE(test::CreateDir(encoded_frames_path_to_folder_));
    frame_paths_ = {
        .path_to_folder = encoded_frames_path_to_folder_,
        .prefix = std::string(kPrefix),
        .suffix =
            codec_type_ == VideoCodecType::kVideoCodecH264 ? ".264" : ".265",
    };
  }

  ~CreateIvfFileFromFramesTest() override {
    test::RemoveFile(ivf_file_path_);
    // test::RemoveNonEmptyDir(encoded_frames_path_to_folder_);
  }

  // Creates a frame name with the given `frame_name` and returns the full path
  // to the frame.
  std::string CreateFrameAndAddData(absl::string_view frame_name,
                                    ArrayView<const uint8_t> data) {
    StringBuilder frame;
    frame << frame_name << frame_paths_.suffix;
    const std::string frame_path =
        test::JoinFilename(encoded_frames_path_to_folder_, frame.str());
    RTC_CHECK(CreateAndWriteDataToFile(frame_path, data))
        << "Failed to write data to file: " << frame_path;
    return frame_path;
  }

  const VideoCodecType codec_type_;
  const std::string ivf_file_path_ =
      test::JoinFilename(testing::TempDir(), "test.ivf");
  const std::string encoded_frames_path_to_folder_ =
      test::JoinFilename(testing::TempDir(), std::to_string(CreateRandomId()));
  FramePaths frame_paths_;
};

INSTANTIATE_TEST_SUITE_P(DifferentCodecTypes,
                         CreateIvfFileFromFramesTest,
                         Values(VideoCodecType::kVideoCodecH264,
                                VideoCodecType::kVideoCodecH265));

TestClip GetTestClip() {
  TempY4mFileCreator temp_y4m_file_creator(kWidth, kHeight,
                                           /*framerate=*/30);
  temp_y4m_file_creator.CreateTempY4mFile(/*file_content=*/{});
  return TestClip::CreateY4mClip(temp_y4m_file_creator.y4m_filepath(),
                                 VideoCodecMode::kRealtimeVideo);
}

TEST_P(CreateIvfFileFromFramesTest, CreatesIvfFileFromTwoFrames) {
  // Create two frames in encoded_frames_.path_to_folder.
  const std::string frame_1_path =
      CreateFrameAndAddData("frm-000000", Frame1Data());
  const std::string frame_2_path =
      CreateFrameAndAddData("frm-000001", Frame2Data());

  EXPECT_TRUE(CreateIvfFileFromFrames(codec_type_, GetTestClip(), frame_paths_,
                                      ivf_file_path_));

  // To test the creation of the IVF file, we read the IVF file and check the
  // frames.
  std::unique_ptr<IvfFileReader> reader =
      IvfFileReader::Create(FileWrapper::OpenReadOnly(ivf_file_path_));

  // Check first frame.
  std::optional<EncodedImage> frame = reader->NextFrame();
  ASSERT_TRUE(frame.has_value());
  EXPECT_THAT(ArrayView<const uint8_t>(frame->data(), frame->size()),
              ElementsAreArray(Frame1Data()));

  // Check second frame.
  frame = reader->NextFrame();
  ASSERT_TRUE(frame.has_value());
  EXPECT_THAT(ArrayView<const uint8_t>(frame->data(), frame->size()),
              ElementsAreArray(Frame2Data()));
}

TEST_P(CreateIvfFileFromFramesTest, DifferentLengthFrameFileNames) {
  // Create two frames in encoded_frames_.path_to_folder.
  const std::string frame_1_path =
      CreateFrameAndAddData("frm-10", Frame1Data());
  const std::string frame_2_path = CreateFrameAndAddData("frm-9", Frame2Data());

  EXPECT_FALSE(CreateIvfFileFromFrames(codec_type_, GetTestClip(), frame_paths_,
                                       ivf_file_path_));
}

TEST_P(CreateIvfFileFromFramesTest,
       FailsWhenIvfFilePathDoesNotHaveIvfExtension) {
  EXPECT_FALSE(CreateIvfFileFromFrames(codec_type_, GetTestClip(), frame_paths_,
                                       "test.mp4"));
}

}  // namespace
}  // namespace webrtc
