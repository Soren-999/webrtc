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
#include <cstdio>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "api/array_view.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"
#include "rtc_base/system/file_wrapper.h"

namespace webrtc {

namespace {

// Default number of bytes to read from the file at a time.
constexpr size_t kBatchSize = 10000;

// The size of a shortened NALU start sequence {0 0 1}, that may be used if
// not the first NALU of an access unit or an SPS or PPS block.
const size_t kNaluShortStartSequenceSize = 3;
// The size of a full NALU start sequence {0 0 0 1}, used for the first NALU
// of an access unit, and for SPS and PPS blocks.
const size_t kNaluLongStartSequenceSize = 4;

}  // namespace

std::unique_ptr<AnnexBByteStreamReader> AnnexBByteStreamReader::Create(
    FileWrapper file) {
  return Create(std::move(file), kBatchSize);
}

std::unique_ptr<AnnexBByteStreamReader> AnnexBByteStreamReader::Create(
    FileWrapper file,
    size_t batch_size) {
  RTC_CHECK_GT(batch_size, 2 * kNaluLongStartSequenceSize)
      << "Batch size must be bigger than twice the size of a start sequence.";

  auto reader = std::unique_ptr<AnnexBByteStreamReader>(
      new AnnexBByteStreamReader(std::move(file), batch_size));
  if (!reader->Reset()) {
    return nullptr;
  }
  return reader;
}

AnnexBByteStreamReader::~AnnexBByteStreamReader() {
  // The deletion is done by the destructor of `FileWrapper`.
  file_.Close();
}

bool AnnexBByteStreamReader::Reset() {
  has_error_ = true;

  if (!file_.Rewind()) {
    RTC_LOG(LS_ERROR) << "Failed to rewind the .26x file";
    return false;
  }

  // Determine file size to know where the EOF is.
  std::optional<size_t> maybe_file_size = file_.FileSize();
  if (!maybe_file_size.has_value()) {
    RTC_LOG(LS_ERROR) << "Cannot determine the size of the file.";
    return false;
  }
  file_size_ = maybe_file_size.value();

  has_error_ = false;
  offset_ = 0;

  return true;
}

std::optional<std::vector<uint8_t>>
AnnexBByteStreamReader::ProcessBufferForNaluDeliminator(
    const rtc::ArrayView<const uint8_t> buffer,
    std::optional<int64_t>& nalu_start_idx) {
  const size_t end = buffer.size() - kNaluShortStartSequenceSize;

  for (size_t i = 0; i < end;) {
    if (buffer[i + 2] > 1) {
      i += 3;
    } else if (buffer[i + 2] == 1) {
      if (buffer[i + 1] == 0 && buffer[i] == 0) {
        if (!nalu_start_idx.has_value()) {
          // Set the start index of the NALU. `offset_` + i points to the 0
          // indicated with * in {0 0* 0 1} or {0* 0 1}. Need to subtract 1
          // from this when the start sequence is 4 bytes. Check first if the
          // buffer can include 3 bytes before the 0x01 in the start sequence.
          nalu_start_idx = offset_ + static_cast<int64_t>(i);
          if (i > 0) {
            nalu_start_idx.value() -= buffer[i - 1] == 0 ? 1 : 0;
          }
        } else {
          // Found another NAL unit than the one we were looking for. Thus we
          // can derive the length of NAL unit in focus and set the payload.
          int64_t start_offset_second_nalu = offset_ + static_cast<int64_t>(i);
          if (i > 0) {
            // See above.
            start_offset_second_nalu -= buffer[i - 1] == 0 ? 1 : 0;
          }

          std::vector<uint8_t> nalu_payload(start_offset_second_nalu -
                                            nalu_start_idx.value());
          file_.SeekTo(nalu_start_idx.value());
          file_.Read(nalu_payload.data(),
                     start_offset_second_nalu - nalu_start_idx.value());
          // Make sure that the offset is set to the start of the second NALU.
          offset_ = start_offset_second_nalu;
          return nalu_payload;
        }
      }
      i += 3;
    } else {
      ++i;
    }
  }

  // Proceed to next batch.
  offset_ += end;

  // Make sure that a 4 byte start sequence at the end of the buffer is not lost
  if (end && !buffer[end - 1] && !buffer[end] && !buffer[end + 1] &&
      buffer[end + 2] == 1) {
    --offset_;
  }

  return std::nullopt;
}

std::optional<std::vector<uint8_t>> AnnexBByteStreamReader::NextNalUnit() {
  if (has_error_) {
    return std::nullopt;
  }

  if (offset_ >= static_cast<int64_t>(file_size_)) {
    // No data to read.
    RTC_LOG(LS_INFO) << "Has reached end of file, no more data to read.";
    return std::vector<uint8_t>();
  }

  // Start index of the NALU, including the start sequence of 3 or 4 bytes.
  std::optional<int64_t> nalu_start_idx;

  // Bytes read from the file.
  auto buffer = std::make_unique<uint8_t[]>(batch_size_);
  size_t bytes_read;

  while (!file_.ReadEof()) {
    file_.SeekTo(offset_);
    bytes_read = file_.Read(buffer.get(), batch_size_);

    if (bytes_read < batch_size_ && !file_.ReadEof()) {
      has_error_ = true;
      return std::nullopt;
    }

    std::optional<std::vector<uint8_t>> maybe_nalu_payload =
        ProcessBufferForNaluDeliminator(
            rtc::ArrayView<const uint8_t>(buffer.get(), bytes_read),
            nalu_start_idx);
    if (maybe_nalu_payload.has_value()) {
      return maybe_nalu_payload;
    }
  }

  if (!nalu_start_idx.has_value()) {
    RTC_LOG(LS_WARNING) << "No NALU found in the file, check whether the file "
                           "actually contains a .264 stream as explaned in "
                           "https://www.itu.int/rec/T-REC-H.264 Annex B.";
    has_error_ = true;
    return std::nullopt;
  }

  RTC_CHECK(nalu_start_idx.has_value());
  RTC_CHECK(file_.ReadEof());

  // Reached end of file. Process the last NAL unit.
  file_.SeekTo(nalu_start_idx.value());
  // Because of the substraction in `ProcessBufferForNaluDeliminator()`, we need
  // to increase the offset here.
  offset_ += kNaluShortStartSequenceSize;
  std::vector<uint8_t> nalu_payload(offset_ - nalu_start_idx.value());
  file_.Read(nalu_payload.data(), offset_ - nalu_start_idx.value());

  return nalu_payload;
}

}  // namespace webrtc
