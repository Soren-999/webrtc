/*
 * Copyright 2025 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#include "video/corruption_detection/evaluation/utils.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <span>
#include <string>

#include "absl/strings/string_view.h"
#include "api/array_view.h"
#include "api/video/video_codec_type.h"
#include "api/video_codecs/sdp_video_format.h"
#include "api/video_codecs/video_codec.h"
#include "rtc_base/checks.h"
#include "rtc_base/strings/string_builder.h"
#include "rtc_base/system/file_wrapper.h"
#include "test/testsupport/file_utils.h"

namespace webrtc {
namespace {

constexpr char kFrameHeader[] = "FRAME\n";

// Reading 40 bytes from the Y4M header should be enough to get the resolution
// and framerate. The header starts with: `YUV4MPEG2 W<WIDTH> H<HEIGTH>
// F<NUMERATOR>:<DENOMINATOR>`.
constexpr int kHeaderBytesToRead = 40;

#if defined(WEBRTC_WIN)
constexpr absl::string_view kPathDelimiter = "\\";
#else
constexpr absl::string_view kPathDelimiter = "/";
#endif

// ffmpeg -s 16x16 -f rawvideo -pix_fmt yuv420p -r 30 -i /dev/zero -c:v libx264
// -qmin 38 -qmax 38 -crf 38 -profile:v baseline -frames:v 2 -y out.264
// where kH264OneFrameData is the first frame only.
constexpr int kH264FirstFrameSize = 55;
constexpr int kH264SecondFrameSize = 8;
constexpr std::array<uint8_t, kH264FirstFrameSize> kH264OneFrameData = {
    0x00, 0x00, 0x00, 0x01, 0x67, 0x42, 0xC0, 0x0A, 0xD9, 0x1E, 0x84,
    0x00, 0x00, 0x03, 0x00, 0x04, 0x00, 0x00, 0x03, 0x00, 0xF0, 0x3C,
    0x48, 0x99, 0x20, 0x00, 0x00, 0x00, 0x01, 0x68, 0xCB, 0x80, 0xC4,
    0xB2, 0x00, 0x00, 0x01, 0x65, 0x88, 0x84, 0xF1, 0x18, 0xA0, 0x00,
    0x20, 0x5B, 0x1C, 0x00, 0x04, 0x07, 0xE3, 0x80, 0x00, 0x80, 0xFE};
constexpr std::array<uint8_t, kH264SecondFrameSize> kH264SecondFrameData = {
    0x00, 0x00, 0x00, 0x01, 0x41, 0x9A, 0x39, 0xEA};

// ffmpeg -s 16x16 -f rawvideo -pix_fmt yuv420p -r 30 -i /dev/zero -c:v libx265
// -x265-params "no-weightp=1:no-weightb=1" -qmin 38 -qmax 38 -crf 38 -frames:v
// 2 -y out.265
// where kH265OneFrameData is the first frame only.
constexpr int kH265FirstFrameSize = 100;
constexpr int kH265SecondFrameSize = 13;
constexpr std::array<uint8_t, kH265FirstFrameSize> kH265OneFrameData = {
    0x00, 0x00, 0x00, 0x01, 0x40, 0x01, 0x0C, 0x01, 0xFF, 0xFF, 0x01, 0x60,
    0x00, 0x00, 0x03, 0x00, 0x90, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00,
    0x1E, 0x95, 0x98, 0x09, 0x00, 0x00, 0x00, 0x01, 0x42, 0x01, 0x01, 0x01,
    0x60, 0x00, 0x00, 0x03, 0x00, 0x90, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03,
    0x00, 0x1E, 0xA0, 0x88, 0x45, 0x96, 0x56, 0x6A, 0xBC, 0xAE, 0x68, 0x08,
    0x00, 0x00, 0x03, 0x00, 0x08, 0x00, 0x00, 0x03, 0x00, 0xF0, 0x40, 0x00,
    0x00, 0x00, 0x01, 0x44, 0x01, 0xC1, 0x73, 0xC0, 0x89, 0x00, 0x00, 0x01,
    0x28, 0x01, 0xAF, 0x0C, 0x60, 0xF6, 0x85, 0x1F, 0xF8, 0x0B, 0x8F, 0x9B,
    0xA1, 0xEB, 0x2F, 0x80};
constexpr std::array<uint8_t, kH265SecondFrameSize> kH265SecondFrameData = {
    0x00, 0x00, 0x00, 0x01, 0x02, 0x01, 0xD0,
    0x09, 0x7E, 0x61, 0x8C, 0xFC, 0x8C};

}  // namespace

TempY4mFileCreator::TempY4mFileCreator(int width, int height, int framerate)
    : width_(width),
      height_(height),
      framerate_(framerate),
      frame_size_(width * height * 3 / 2),
      y4m_filepath_(test::TempFilename(test::OutputPath(), "temp_video")) {
  // A file with the given name path should just have been created.
  RTC_CHECK_EQ(test::GetFileSize(y4m_filepath_), 0);
}

TempY4mFileCreator::~TempY4mFileCreator() {
  RTC_CHECK(test::RemoveFile(y4m_filepath_));
}

void TempY4mFileCreator::CreateTempY4mFile(
    std::span<const uint8_t> file_content) {
  RTC_CHECK_EQ(file_content.size() % frame_size_, 0)
      << "Content size is not a multiple of frame size. Probably some data is "
         "missing.";
  FileWrapper video_file = FileWrapper::OpenWriteOnly(y4m_filepath_);
  RTC_CHECK(video_file.is_open());

  WriteFileHeader(video_file);

  // Write frame content.
  int frame_number = file_content.size() / frame_size_;
  for (int frame_index = 0; frame_index < frame_number; ++frame_index) {
    RTC_CHECK(video_file.Write(kFrameHeader, sizeof(kFrameHeader) - 1));
    RTC_CHECK_LT(frame_size_ * frame_index, file_content.size());
    RTC_CHECK(video_file.Write(file_content.data() + frame_size_ * frame_index,
                               frame_size_));
  }

  RTC_CHECK(video_file.Flush());
}

void TempY4mFileCreator::WriteFileHeader(FileWrapper& video_file) const {
  StringBuilder frame_header;
  frame_header << "YUV4MPEG2 W" << width_ << " H" << height_ << " F"
               << framerate_ << ":1 C420\n";
  RTC_CHECK(video_file.Write(frame_header.str().c_str(), frame_header.size()));
}

Y4mMetadata ReadMetadataFromY4mHeader(absl::string_view clip_path) {
  FILE* file = fopen(std::string(clip_path).c_str(), "r");
  RTC_CHECK(file) << "Could not open " << clip_path;

  char header[kHeaderBytesToRead];
  RTC_CHECK(fgets(header, sizeof(header), file) != nullptr)
      << "File " << clip_path << " is too small";
  fclose(file);
  int fps_numerator;
  int fps_denominator;
  int width;
  int height;
  RTC_CHECK_EQ(sscanf(header, "YUV4MPEG2 W%u H%u F%u:%u", &width, &height,
                      &fps_numerator, &fps_denominator),
               4);
  RTC_CHECK_NE(fps_denominator, 0);
  return {.width = width,
          .height = height,
          .framerate = fps_numerator / fps_denominator};
}

SdpVideoFormat GetSdpVideoFormat(VideoCodecType type) {
  switch (type) {
    case VideoCodecType::kVideoCodecVP8:
      return SdpVideoFormat::VP8();
    case VideoCodecType::kVideoCodecVP9:
      return SdpVideoFormat::VP9Profile0();
    case VideoCodecType::kVideoCodecAV1:
      return SdpVideoFormat::AV1Profile0();
    case VideoCodecType::kVideoCodecH264:
      return SdpVideoFormat::H264();
    default:
      RTC_FATAL() << "Codec type " << CodecTypeToPayloadString(type)
                  << " is not supported.";
  }
}

std::string GetFileNameFromPath(absl::string_view path) {
  RTC_CHECK(!path.empty());
  std::string filename;

  size_t last_delimiter_pos = path.rfind(kPathDelimiter);
  if (last_delimiter_pos == std::string::npos) {
    filename = path;
  } else {
    filename = path.substr(last_delimiter_pos + 1);
  }

  // Update the `last_dot_pos`.
  size_t last_dot_pos = filename.rfind('.');
  if (last_dot_pos == std::string::npos) {
    return filename;
  } else {
    return filename.substr(0, last_dot_pos);
  }
}

ArrayView<const uint8_t> OneFrameH264Data() {
  return kH264OneFrameData;
}

ArrayView<const uint8_t> TwoFramesH264Data() {
  static std::array<uint8_t, kH264FirstFrameSize + kH264SecondFrameSize>
      combined;
  std::copy(kH264OneFrameData.begin(), kH264OneFrameData.end(),
            combined.begin());
  std::copy(kH264SecondFrameData.begin(), kH264SecondFrameData.end(),
            combined.begin() + kH264OneFrameData.size());
  return combined;
}

ArrayView<const uint8_t> OneFrameH265Data() {
  return kH265OneFrameData;
}

ArrayView<const uint8_t> TwoFramesH265Data() {
  static std::array<uint8_t, kH265FirstFrameSize + kH265SecondFrameSize>
      combined;
  std::copy(kH265OneFrameData.begin(), kH265OneFrameData.end(),
            combined.begin());
  std::copy(kH265SecondFrameData.begin(), kH265SecondFrameData.end(),
            combined.begin() + kH265OneFrameData.size());
  return combined;
}

}  // namespace webrtc
