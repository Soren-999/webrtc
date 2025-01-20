/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_VIDEO_CODING_UTILITY_ANNEXB_RAW_H26X_STREAM_READER_H_
#define MODULES_VIDEO_CODING_UTILITY_ANNEXB_RAW_H26X_STREAM_READER_H_

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "api/array_view.h"
#include "rtc_base/system/file_wrapper.h"

namespace webrtc {

// Reads, parses and returns one NAL (Network Abstraction Layer) unit at a time
// by calling the `NextNalUnit()` method. The given `file` is expected to be
// encoded with H.264 or H.265 codec and written to the `file` following Annex B
// format as defined in https://www.itu.int/rec/T-REC-H.264.
//
// TODO: b/358039777 - Check if the .h26x files append something at the
// end. Hence, last NALU might not correct.
class AnnexBByteStreamReader {
 public:
  // Creates AnnexBByteStreamReader. Returns nullptr if error acquired.
  static std::unique_ptr<AnnexBByteStreamReader> Create(FileWrapper file);
  // `batch_size` is the number of bytes to read from the file at a time.
  static std::unique_ptr<AnnexBByteStreamReader> Create(FileWrapper file,
                                                        size_t batch_size);
  ~AnnexBByteStreamReader();

  AnnexBByteStreamReader(const AnnexBByteStreamReader&) = delete;
  AnnexBByteStreamReader& operator=(const AnnexBByteStreamReader&) = delete;

  // Reinitializes reader. Returns false if any error acquired.
  bool Reset();

  // Returns the next NAL (Network Abstraction Layer) unit or std::nullopt if
  // any error acquired. Always returns std::nullopt after first error was
  // spotted. Returns an empty vector if there is no more data to read.
  std::optional<std::vector<uint8_t>> NextNalUnit();

 private:
  explicit AnnexBByteStreamReader(FileWrapper file, size_t batch_size)
      : file_(std::move(file)), batch_size_(batch_size) {}

  // Searches the `buffer` for the start sequence of a NALU. It finds the start
  // sequence twice to be able to derive the length and hence the payload of the
  // NALU in focus. If the start sequence is not found, it returns std::nullopt.
  std::optional<std::vector<uint8_t>> ProcessBufferForNaluDeliminator(
      rtc::ArrayView<const uint8_t> buffer,
      std::optional<int64_t>& nalu_start_idx);

  FileWrapper file_;
  size_t file_size_;
  // Number of bytes to read from the file at a time.
  size_t batch_size_;
  bool has_error_;
  // Offset with respect to the beginning of the file.
  int64_t offset_;
};

}  // namespace webrtc

#endif  // MODULES_VIDEO_CODING_UTILITY_ANNEXB_RAW_H26X_STREAM_READER_H_
