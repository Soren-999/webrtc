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

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <ios>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "absl/strings/string_view.h"
#include "api/array_view.h"
#include "api/video/encoded_image.h"
#include "api/video/video_codec_type.h"
#include "modules/video_coding/utility/ivf_file_writer.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"
#include "rtc_base/strings/string_builder.h"
#include "test/testsupport/file_utils.h"
#include "video/corruption_detection/evaluation/test_clip.h"

namespace webrtc {

namespace {

// 90kHz clock for video.
constexpr int kRtpTimestampFreq = 90'000;

// Checks that the frame names are valid, by looking at the length of the names.
// Returns true if the frame names are valid, false otherwise.
bool CheckFrameNames(const ArrayView<const std::string> frames) {
  if (frames.empty()) {
    // Not necessarily an error.
    RTC_LOG(LS_WARNING) << "No frames found in the given folder.";
    return true;
  }

  // Check that all the frames have the same length, in order to ensure that
  // the frames are sorted in ascending order when lexicographically sorted.
  // Otherwise frm-10.h264 would be before frm-9.h264, which is not correct.
  const size_t length = frames[0].size();
  for (const std::string& frame : frames) {
    if (frame.size() != length) {
      RTC_LOG(LS_ERROR)
          << "The frame names have different lengths, cannot ensure that the "
             "frames are sorted in ascending lexicographically order.";
      return false;
    }
  }

  return true;
}

// Checks that the given `file_name` matches the given `pattern`. The `pattern`
// is a regex that consists of a prefix, followed by one or more digits
// (represented as "\\d+"), followed by a suffix.
bool RegexMatcher(absl::string_view file_name, absl::string_view pattern) {
  size_t d_pos = pattern.find("\\d+");
  if (d_pos == absl::string_view::npos) {
    return false;
  }

  absl::string_view prefix = pattern.substr(0, d_pos);
  absl::string_view suffix = pattern.substr(d_pos + 3);

  if (!file_name.starts_with(prefix) || !file_name.ends_with(suffix)) {
    return false;
  }

  absl::string_view middle = file_name.substr(
      prefix.length(), file_name.length() - prefix.length() - suffix.length());

  if (middle.empty()) {
    // "\\d+" requires at least one digit.
    return false;
  }

  for (char c : middle) {
    if (!isdigit(c)) {
      return false;
    }
  }
  return true;
}

// Finds all the files in the given directory that match the given `pattern`.
// The `pattern` should be a regex. The files are sorted in ascending order
// before returning.
std::vector<std::string> FindingMatchingFiles(absl::string_view directory,
                                              absl::string_view pattern) {
  std::vector<std::string> matching_files;

  std::optional<std::vector<std::string>> dir_content =
      test::ReadDirectory(directory);
  RTC_CHECK(dir_content.has_value())
      << "Failed to read directory: " << directory;

  for (const std::string& entry : *dir_content) {
    if (test::FileExists(entry)) {
      if (RegexMatcher(test::FileName(entry), pattern)) {
        matching_files.push_back(entry);
      }
    } else if (test::DirExists(entry)) {
      RTC_LOG(LS_ERROR) << "Found directory inside of " << directory
                        << ". This is not supported.";
    }
  }

  std::sort(matching_files.begin(), matching_files.end());
  return matching_files;
}

}  // namespace

bool CreateIvfFileFromFrames(VideoCodecType codec_type,
                             const TestClip& clip,
                             const FramePaths& frame_paths,
                             absl::string_view ivf_file_path) {
  if (!ivf_file_path.ends_with(".ivf")) {
    RTC_LOG(LS_ERROR) << "The given path does not have the .ivf extension.";
    return false;
  }

  std::vector<std::string> frames;
  // Expected format: <prefix><frame_number><suffix>, where <frame_number> is
  // zero-padded and can be any number of digits.
  StringBuilder frame_name_pattern;
  frame_name_pattern << frame_paths.prefix << "\\d+" << frame_paths.suffix;
  // `frames` is sorted in ascending lexicographic order, such that the first
  // index in `frames` is the first frame in the IVF file.
  frames = FindingMatchingFiles(frame_paths.path_to_folder,
                                frame_name_pattern.str());
  if (!CheckFrameNames(frames)) {
    return false;
  }

  std::unique_ptr<IvfFileWriter> ivf_writer =
      IvfFileWriter::Wrap(ivf_file_path, /*byte_limit=*/0);
  if (ivf_writer == nullptr) {
    RTC_LOG(LS_ERROR) << "Could not create IVF file writer.";
    return false;
  }

  uint32_t rtp_timestamp_interval = kRtpTimestampFreq / clip.framerate();
  // IVF file writer requires the first frame to have a non-zero RTP timestamp.
  uint32_t rtp_timestamp = 1;

  // Emplace all the frames into the IVF file.
  for (const std::string& frame : frames) {
    std::ifstream frame_file(frame, std::ios::binary);
    if (!frame_file.is_open()) {
      RTC_LOG(LS_ERROR) << "Could not open frame file: " << frame;
      return false;
    }

    frame_file.seekg(0, std::ios::end);
    size_t data_size = frame_file.tellg();
    frame_file.seekg(0, std::ios::beg);

    std::vector<char> data(data_size);
    frame_file.read(data.data(), data_size);
    frame_file.close();

    EncodedImage encoded_image;
    encoded_image.SetEncodedData(EncodedImageBuffer::Create(
        reinterpret_cast<uint8_t*>(data.data()), data.size()));
    encoded_image._encodedWidth = clip.width();
    encoded_image._encodedHeight = clip.height();
    encoded_image.SetRtpTimestamp(rtp_timestamp);
    rtp_timestamp += rtp_timestamp_interval;

    if (!ivf_writer->WriteFrame(encoded_image, codec_type)) {
      RTC_LOG(LS_ERROR) << "Could not write frame to IVF file.";
      return false;
    }
  }

  return true;
}

}  // namespace webrtc
