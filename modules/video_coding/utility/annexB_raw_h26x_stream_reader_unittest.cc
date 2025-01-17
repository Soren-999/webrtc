/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/video_coding/utility/annexB_raw_h26x_stream_reader.h"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "absl/strings/string_view.h"
#include "rtc_base/system/file_wrapper.h"
#include "test/gmock.h"
#include "test/gtest.h"
#include "test/testsupport/file_utils.h"

namespace webrtc {
namespace {

using ::testing::ElementsAreArray;
using ::testing::TestWithParam;
using ::testing::Values;

constexpr size_t kSmallBatchSize = 9;
constexpr size_t kBigBatchSize = 1000;

constexpr uint8_t kCodedFrameH264SpsPpsIdrAndInterSlice[] = {
    0x00, 0x00, 0x00, 0x01, 0x67, 0x42, 0xc0, 0x0a, 0xd9, 0x1e, 0x84,
    0x00, 0x00, 0x03, 0x00, 0x04, 0x00, 0x00, 0x03, 0x00, 0xf0, 0x3c,
    0x48, 0x99, 0x20, 0x00, 0x00, 0x00, 0x01, 0x68, 0xcb, 0x80, 0xc4,
    0xb2, 0x00, 0x00, 0x01, 0x65, 0x88, 0x84, 0xf1, 0x18, 0xa0, 0x00,
    0x20, 0x5b, 0x1c, 0x00, 0x04, 0x07, 0xe3, 0x80, 0x00, 0x80, 0xfe,
    0x00, 0x00, 0x00, 0x01, 0x41, 0x9a, 0x39, 0xea};
constexpr uint8_t kCodedFrameH265VpsSpsPpsSeiAndIdr[] = {
    0x00, 0x00, 0x00, 0x01, 0x40, 0x01, 0x0c, 0x01, 0xff, 0xff, 0x01, 0x60,
    0x00, 0x00, 0x03, 0x00, 0x90, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03, 0x00,
    0x1e, 0x95, 0x98, 0x09, 0x00, 0x00, 0x00, 0x01, 0x42, 0x01, 0x01, 0x01,
    0x60, 0x00, 0x00, 0x03, 0x00, 0x90, 0x00, 0x00, 0x03, 0x00, 0x00, 0x03,
    0x00, 0x1e, 0xa0, 0x88, 0x45, 0x96, 0x56, 0x6a, 0xbc, 0xae, 0x68, 0x08,
    0x00, 0x00, 0x03, 0x00, 0x08, 0x00, 0x00, 0x03, 0x00, 0xf0, 0x40, 0x00,
    0x00, 0x00, 0x01, 0x44, 0x01, 0xc1, 0x73, 0xd0, 0x89, 0x00, 0x00, 0x01,
    0x4e, 0x01, 0x05, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xee,
    0x2c, 0xa2, 0xde, 0x09, 0xb5, 0x17, 0x47, 0xdb, 0xbb, 0x55, 0xa4, 0xfe,
    0x7f, 0xc2, 0xfc, 0x4e, 0x00, 0x00, 0x01, 0x28, 0x01, 0xaf, 0x08, 0x60,
    0xf2, 0xe3, 0x95, 0x7f, 0xfa, 0x51, 0xdf, 0xed, 0x3a, 0x7f, 0x52, 0xbc,
    0x00, 0x00, 0x00, 0x01, 0x02, 0x01, 0xd0, 0x09, 0x7e, 0x10, 0xc6, 0x10,
    0xc0, 0xfb, 0x8c};

class AnnexBByteStreamReaderTest : public TestWithParam<size_t> {
 protected:
  AnnexBByteStreamReaderTest()
      : filename_(test::TempFilename(test::OutputPath(), "test_file.264")),
        file_(FileWrapper::OpenWriteOnly(filename_)) {}

  void TearDown() override {
    EXPECT_TRUE(file_.Close());
    test::RemoveFile(filename_);
  }

  bool WriteH264DataToFile(const uint8_t* const data, size_t size) {
    if (!file_.Write(data, size)) {
      return false;
    }
    if (!file_.Close()) {
      return false;
    }
    return true;
  }

  bool CreateReader(const uint8_t* const data, size_t size) {
    EXPECT_TRUE(WriteH264DataToFile(data, size));
    FileWrapper file = FileWrapper::OpenReadOnly(filename_);
    reader_ = AnnexBByteStreamReader::Create(std::move(file), GetParam());
    return reader_ != nullptr;
  }

  std::unique_ptr<AnnexBByteStreamReader> reader_;

 private:
  std::string filename_;
  FileWrapper file_;
};

INSTANTIATE_TEST_SUITE_P(DifferentBatchSizes,
                         AnnexBByteStreamReaderTest,
                         Values(kSmallBatchSize, kBigBatchSize));

TEST_P(AnnexBByteStreamReaderTest, ReadNonH264Data) {
  constexpr uint8_t kNonH264Data[] = {0x45, 0x4D, 0x49, 0x4C, 0x20, 0x56,
                                      0x41, 0x52, 0x44, 0x41, 0x52};
  ASSERT_TRUE(CreateReader(kNonH264Data, sizeof(kNonH264Data)));
  EXPECT_FALSE(reader_->NextNalUnit().has_value());
}

TEST_P(AnnexBByteStreamReaderTest, NaluWith3BytesStartSequence) {
  constexpr uint8_t kOneNaluWithStartSequence3Bytes[] = {0x00, 0x00, 0x01, 0x0a,
                                                         0xd9, 0x1e, 0x84};
  ASSERT_TRUE(CreateReader(kOneNaluWithStartSequence3Bytes,
                           sizeof(kOneNaluWithStartSequence3Bytes)));
  std::optional<std::vector<uint8_t>> nal_unit = reader_->NextNalUnit();
  EXPECT_TRUE(nal_unit.has_value());
  EXPECT_THAT(nal_unit.value(),
              ElementsAreArray(kOneNaluWithStartSequence3Bytes));
}

TEST_P(AnnexBByteStreamReaderTest, NaluWith4BytesStartSequence) {
  constexpr uint8_t kOneNaluWithStartSequence4Bytes[] = {
      0x00, 0x00, 0x00, 0x01, 0x0a, 0xd9, 0x1e, 0x84};
  ASSERT_TRUE(CreateReader(kOneNaluWithStartSequence4Bytes,
                           sizeof(kOneNaluWithStartSequence4Bytes)));
  std::optional<std::vector<uint8_t>> nal_unit = reader_->NextNalUnit();
  EXPECT_TRUE(nal_unit.has_value());
  EXPECT_THAT(nal_unit.value(),
              ElementsAreArray(kOneNaluWithStartSequence4Bytes));
}

TEST_P(AnnexBByteStreamReaderTest, RemoveLeadingZerosAndKeepTrailingZeros) {
  constexpr uint8_t kOneNaluWithStartSequenceWithLeadingAndTrailingZeros[] = {
      0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01,
      0x0a, 0xd9, 0x1e, 0x84, 0x00, 0x00, 0x00, 0x00,
  };
  ASSERT_TRUE(CreateReader(
      kOneNaluWithStartSequenceWithLeadingAndTrailingZeros,
      sizeof(kOneNaluWithStartSequenceWithLeadingAndTrailingZeros)));
  std::optional<std::vector<uint8_t>> nal_unit = reader_->NextNalUnit();
  EXPECT_TRUE(nal_unit.has_value());
  EXPECT_THAT(nal_unit.value(),
              ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x0a, 0xd9, 0x1e, 0x84,
                                0x00, 0x00, 0x00, 0x00}));
}

// Test all the edge cases that can appear while reading from the file.
TEST_P(AnnexBByteStreamReaderTest, StartSequenceAtTheStartOfBuffer) {
  if (GetParam() == kBigBatchSize) {
    GTEST_SKIP();
  }

  const uint8_t kStartSequenceAtEdgeOfBuffer[] = {
      0x00, 0x00, 0x00, 0x01, 0x0a, 0xd9, 0x1e, 0x84, 0xae,  // 9 bytes
      0x00, 0x00, 0x00, 0x01,  // Start sequence right after first buffer.
      0x15, 0x0a, 0xd9, 0x1e, 0x11,
  };
  ASSERT_TRUE(CreateReader(kStartSequenceAtEdgeOfBuffer,
                           sizeof(kStartSequenceAtEdgeOfBuffer)));
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x0a, 0xd9, 0x1e, 0x84, 0xae}));
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x15, 0x0a, 0xd9, 0x1e, 0x11}));
}

TEST_P(AnnexBByteStreamReaderTest, StartSequenceAtEdgeOfBufferOneZero) {
  if (GetParam() == kBigBatchSize) {
    GTEST_SKIP();
  }

  const uint8_t kStartSequenceAtEdgeOfBufferOneZero[] = {
      0x00,
      0x00,
      0x00,
      0x01,
      0x0a,
      0xd9,
      0x1e,
      0x84,
      0x00,  // 9 bytes
      0x00,
      0x00,
      0x01,  // Start sequence right after the buffer with 1 zero in the
             // previous buffer.
      0x15,
      0x0a,
      0xd9,
      0x1e,
      0x11,
  };
  ASSERT_TRUE(CreateReader(kStartSequenceAtEdgeOfBufferOneZero,
                           sizeof(kStartSequenceAtEdgeOfBufferOneZero)));
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x0a, 0xd9, 0x1e, 0x84}));
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x15, 0x0a, 0xd9, 0x1e, 0x11}));
}

TEST_P(AnnexBByteStreamReaderTest, StartSequenceAtEdgeOfBufferTwoZeros) {
  if (GetParam() == kBigBatchSize) {
    GTEST_SKIP();
  }

  const uint8_t kStartSequenceAtEdgeOfBufferTwoZeros[] = {
      0x00,
      0x00,
      0x00,
      0x01,
      0x0a,
      0xd9,
      0x84,
      0x00,
      0x00,  // 9 bytes
      0x00,
      0x01,  // Start sequence right after the buffer with 2 zeros in the
             // previous buffer.
      0x15,
      0x0a,
      0xd9,
      0x1e,
      0x11,
  };
  ASSERT_TRUE(CreateReader(kStartSequenceAtEdgeOfBufferTwoZeros,
                           sizeof(kStartSequenceAtEdgeOfBufferTwoZeros)));
  EXPECT_THAT(reader_->NextNalUnit().value(),
              ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x0a, 0xd9, 0x84}));
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x15, 0x0a, 0xd9, 0x1e, 0x11}));
}

TEST_P(AnnexBByteStreamReaderTest, StartSequenceAtEdgeOfBufferThreeZeros) {
  if (GetParam() == kBigBatchSize) {
    GTEST_SKIP();
  }

  const uint8_t kStartSequenceAtEdgeOfBufferThreeZeros[] = {
      0x00,
      0x00,
      0x00,
      0x01,
      0x0a,
      0x84,
      0x00,
      0x00,
      0x00,  // 9 bytes
      0x01,  // Start sequence right after the buffer with 3 zeros in the
             // previous buffer.
      0x15,
      0x0a,
      0xd9,
      0x1e,
      0x11,
  };
  ASSERT_TRUE(CreateReader(kStartSequenceAtEdgeOfBufferThreeZeros,
                           sizeof(kStartSequenceAtEdgeOfBufferThreeZeros)));
  EXPECT_THAT(reader_->NextNalUnit().value(),
              ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x0a, 0x84}));
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x15, 0x0a, 0xd9, 0x1e, 0x11}));
}

TEST_P(AnnexBByteStreamReaderTest, StartSequenceAtTheEndOfBuffer) {
  const uint8_t kStartSequenceAtEdgeOfBuffer[] = {
      0x00, 0x00, 0x00, 0x01, 0x0a, 0x00, 0x00, 0x00,
      0x01,  // 9 bytes. Start sequence at the end of the buffer.
      0x15, 0x0a, 0xd9, 0x1e, 0x11,
  };
  ASSERT_TRUE(CreateReader(kStartSequenceAtEdgeOfBuffer,
                           sizeof(kStartSequenceAtEdgeOfBuffer)));
  EXPECT_THAT(reader_->NextNalUnit().value(),
              ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x0a}));
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x15, 0x0a, 0xd9, 0x1e, 0x11}));
}

// Test on actual data.
TEST_P(AnnexBByteStreamReaderTest, GetCorrectNaluPayloadOfProperCodecH264File) {
  ASSERT_TRUE(CreateReader(kCodedFrameH264SpsPpsIdrAndInterSlice,
                           sizeof(kCodedFrameH264SpsPpsIdrAndInterSlice)));

  // First NALU.
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x67, 0x42, 0xc0, 0x0a, 0xd9,
                        0x1e, 0x84, 0x00, 0x00, 0x03, 0x00, 0x04, 0x00, 0x00,
                        0x03, 0x00, 0xf0, 0x3c, 0x48, 0x99, 0x20}));
  // Second NALU.
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x68, 0xcb, 0x80, 0xc4, 0xb2}));

  // Third NALU.
  EXPECT_THAT(reader_->NextNalUnit().value(),
              ElementsAreArray({0x00, 0x00, 0x01, 0x65, 0x88, 0x84, 0xf1,
                                0x18, 0xa0, 0x00, 0x20, 0x5b, 0x1c, 0x00,
                                0x04, 0x07, 0xe3, 0x80, 0x00, 0x80, 0xfe}));

  // Fourth NALU.
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x41, 0x9a, 0x39, 0xea}));
}

TEST_P(AnnexBByteStreamReaderTest, GetCorrectNaluPayloadOfProperCodecH265File) {
  ASSERT_TRUE(CreateReader(kCodedFrameH265VpsSpsPpsSeiAndIdr,
                           sizeof(kCodedFrameH265VpsSpsPpsSeiAndIdr)));

  // First NALU, VPS.
  EXPECT_THAT(reader_->NextNalUnit().value(),
              ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x40, 0x01, 0x0c,
                                0x01, 0xff, 0xff, 0x01, 0x60, 0x00, 0x00,
                                0x03, 0x00, 0x90, 0x00, 0x00, 0x03, 0x00,
                                0x00, 0x03, 0x00, 0x1e, 0x95, 0x98, 0x09}));
  // Second NALU, SPS.
  EXPECT_THAT(
      reader_->NextNalUnit().value(),
      ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x42, 0x01, 0x01, 0x01, 0x60,
                        0x00, 0x00, 0x03, 0x00, 0x90, 0x00, 0x00, 0x03, 0x00,
                        0x00, 0x03, 0x00, 0x1e, 0xa0, 0x88, 0x45, 0x96, 0x56,
                        0x6a, 0xbc, 0xae, 0x68, 0x08, 0x00, 0x00, 0x03, 0x00,
                        0x08, 0x00, 0x00, 0x03, 0x00, 0xf0, 0x40}));

  // Third NALU, PPS.
  EXPECT_THAT(reader_->NextNalUnit().value(),
              ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x44, 0x01, 0xc1, 0x73,
                                0xd0, 0x89}));

  // Fourth NALU, SEI.
  EXPECT_THAT(reader_->NextNalUnit().value(),
              ElementsAreArray({0x00, 0x00, 0x01, 0x4e, 0x01, 0x05, 0xff, 0xff,
                                0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xee, 0x2c,
                                0xa2, 0xde, 0x09, 0xb5, 0x17, 0x47, 0xdb, 0xbb,
                                0x55, 0xa4, 0xfe, 0x7f, 0xc2, 0xfc, 0x4e}));

  // Fifth NALU, IDR.
  EXPECT_THAT(reader_->NextNalUnit().value(),
              ElementsAreArray({0x00, 0x00, 0x01, 0x28, 0x01, 0xaf, 0x08,
                                0x60, 0xf2, 0xe3, 0x95, 0x7f, 0xfa, 0x51,
                                0xdf, 0xed, 0x3a, 0x7f, 0x52, 0xbc}));

  // Sixth NALU, Slice.
  EXPECT_THAT(reader_->NextNalUnit().value(),
              ElementsAreArray({0x00, 0x00, 0x00, 0x01, 0x02, 0x01, 0xd0, 0x09,
                                0x7e, 0x10, 0xc6, 0x10, 0xc0, 0xfb, 0x8c}));
}

}  // namespace
}  // namespace webrtc
