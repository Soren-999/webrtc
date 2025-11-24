/*
 * Copyright 2025 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#include "test/video_frame_matcher.h"

#include <cstdint>
#include <ostream>

#include "absl/strings/string_view.h"
#include "api/scoped_refptr.h"
#include "api/video/video_frame.h"
#include "api/video/video_frame_buffer.h"
#include "test/gtest.h"

namespace webrtc {
namespace {

using ::testing::Matcher;
using ::testing::MatchResultListener;

void PrintOneChannelToOs(const uint8_t* const data,
                         int width,
                         int height,
                         std::ostream* os) {
  for (int i = 0; i < height; ++i) {
    for (int j = 0; j < width; ++j) {
      *os << static_cast<int>(data[i * width + j]) << ",";
    }
    *os << "\n";
  }
}

void PrintOneChannelToListener(const uint8_t* const actual_data,
                               int width,
                               int height,
                               MatchResultListener* listener) {
  for (int i = 0; i < height; ++i) {
    for (int j = 0; j < width; ++j) {
      *listener << static_cast<int>(actual_data[i * width + j]) << ",";
    }
    *listener << "\n";
  }
}

enum class SampleType { Y, U, V };

absl::string_view SampleTypeToString(SampleType type) {
  switch (type) {
    case SampleType::Y:
      return "Y";
    case SampleType::U:
      return "U";
    case SampleType::V:
      return "V";
  }
}

}  // namespace

class PixelValuesEqualMatcher {
 public:
  using is_gtest_matcher = void;

  explicit PixelValuesEqualMatcher(const VideoFrame& expected_frame)
      : expected_frame_(expected_frame),
        width_(expected_frame.width()),
        height_(expected_frame.height()) {}

  bool MatchAndExplain(const VideoFrame& actual_frame,
                       MatchResultListener* listener) const {
    EXPECT_EQ(actual_frame.width(), width_);
    EXPECT_EQ(actual_frame.height(), height_);

    const scoped_refptr<I420BufferInterface> expected_frame_buffer =
        expected_frame_.video_frame_buffer()->ToI420();
    const scoped_refptr<I420BufferInterface> actual_frame_buffer =
        actual_frame.video_frame_buffer()->ToI420();
    EXPECT_EQ(actual_frame_buffer->ChromaWidth(),
              expected_frame_buffer->ChromaWidth());
    EXPECT_EQ(actual_frame_buffer->ChromaHeight(),
              expected_frame_buffer->ChromaHeight());

    // The reason for going through all the channels is to make sure that all
    // channels are as expected. Even if one of the channels is not as expected,
    // the test would not terminate until all the channels are checked. This is
    // done in order to give a more detailed error message.
    bool is_same = true;
    is_same &= DataMatricesAreEqual(expected_frame_buffer->DataY(),
                                    actual_frame_buffer->DataY(), width_,
                                    height_, SampleType::Y, listener);

    is_same &= DataMatricesAreEqual(expected_frame_buffer->DataU(),
                                    actual_frame_buffer->DataU(), width_ / 2,
                                    height_ / 2, SampleType::U, listener);

    is_same &= DataMatricesAreEqual(expected_frame_buffer->DataV(),
                                    actual_frame_buffer->DataV(), width_ / 2,
                                    height_ / 2, SampleType::V, listener);

    return is_same;
  }

  void DescribeTo(std::ostream* os) const {
    const scoped_refptr<I420BufferInterface> expected_frame_buffer =
        expected_frame_.video_frame_buffer()->ToI420();

    *os << "is the actual frame to have the following Y channel:\n";
    PrintOneChannelToOs(expected_frame_buffer->DataY(), width_, height_, os);

    *os << "is the actual frame to have the following U channel:\n";
    PrintOneChannelToOs(expected_frame_buffer->DataU(), width_ / 2, height_ / 2,
                        os);

    *os << "and the actual frame to have the following V channel:\n";
    PrintOneChannelToOs(expected_frame_buffer->DataV(), width_ / 2, height_ / 2,
                        os);
  }

  void DescribeNegationTo(std::ostream* os) const {
    const scoped_refptr<I420BufferInterface> expected_frame_buffer =
        expected_frame_.video_frame_buffer()->ToI420();

    *os << "is the actual frame to not have the following Y channel:\n";
    PrintOneChannelToOs(expected_frame_buffer->DataY(), width_, height_, os);

    *os << "is the actual frame to not have the following U channel:\n";
    PrintOneChannelToOs(expected_frame_buffer->DataU(), width_ / 2, height_ / 2,
                        os);

    *os << "and the actual frame to not have the following V channel:\n";
    PrintOneChannelToOs(expected_frame_buffer->DataV(), width_ / 2, height_ / 2,
                        os);
  }

  bool DataMatricesAreEqual(const uint8_t* const expected_data,
                            const uint8_t* const actual_data,
                            int width,
                            int height,
                            SampleType sample_type,
                            MatchResultListener* listener) const {
    EXPECT_LE(width, width_);
    EXPECT_LE(height, height_);
    EXPECT_NE(listener, nullptr);

    for (int i = 0; i < height * width; ++i) {
      if (expected_data[i] != actual_data[i]) {
        absl::string_view sample_type_str = SampleTypeToString(sample_type);

        *listener << "\n"
                  << sample_type_str
                  << " content is not the same. The actual data is:\n";
        PrintOneChannelToListener(actual_data, width, height, listener);
        *listener << "First index to differ is at position (" << (i / width + 1)
                  << ", " << (i % width + 1)
                  << "). Here the expected value was: "
                  << static_cast<int>(expected_data[i])
                  << ", and the actual value was: "
                  << static_cast<int>(actual_data[i]) << ".\n";
        return false;
      }
    }
    return true;
  }

 private:
  const VideoFrame& expected_frame_;

  const int width_;
  const int height_;
};

Matcher<const VideoFrame&> PixelValuesEqual(const VideoFrame& expected_frame) {
  return PixelValuesEqualMatcher(expected_frame);
}

}  // namespace webrtc
