/*
 * Copyright 2025 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_CORRUPTION_DETECTION_EVALUATION_UTILS_H_
#define VIDEO_CORRUPTION_DETECTION_EVALUATION_UTILS_H_

#include <cstdint>
#include <span>
#include <string>

#include "absl/strings/string_view.h"
#include "api/array_view.h"
#include "api/video/video_codec_type.h"
#include "api/video_codecs/sdp_video_format.h"
#include "rtc_base/system/file_wrapper.h"

namespace webrtc {

// Creates a temporary Y4M file with the given `width`, `height` and
// `framerate`. The temporary file is removed when the class is destroyed.
class TempY4mFileCreator {
 public:
  TempY4mFileCreator(int width, int height, int framerate);

  // Removes the temporary created file.
  ~TempY4mFileCreator();

  // Creates a temporary Y4M video file with the content given by
  // `file_content`. `file_content` should have YUV420p format, where each frame
  // is of size `width_ * height_ * 3 / 2` and stack one after another in YYYYUV
  // format.
  //
  // The number of frames depends on the size of `file_content`.
  void CreateTempY4mFile(std::span<const uint8_t> file_content);

  absl::string_view y4m_filepath() const { return y4m_filepath_; }

 private:
  // Writes the file header. It populates file header with the width, height and
  // framerate information given by the class constructor.
  void WriteFileHeader(FileWrapper& video_file) const;

  const int width_;
  const int height_;
  const int framerate_;
  const int frame_size_;

  const std::string y4m_filepath_;
};

struct Y4mMetadata {
  int width = 0;
  int height = 0;
  int framerate = 0;
};

Y4mMetadata ReadMetadataFromY4mHeader(absl::string_view clip_path);

SdpVideoFormat GetSdpVideoFormat(VideoCodecType type);

// Returns the name of the file, after removing the directory and extension.
// E.g. `path/to/dir/filename.extension` returns `filename`.
//    1- `path/to/dir/filename` can include "."
//    2- `extension` cannot include path deliminator.
std::string GetFileNameFromPath(absl::string_view path);

// Returns the H264 data with one and two frames, respectively. The data is for
// a video of size 16x16. The QP for both frames is 38.
ArrayView<const uint8_t> OneFrameH264Data();
ArrayView<const uint8_t> TwoFramesH264Data();

// Returns the H265 data with one and two frames, respectively. The data is for
// a video of size 16x16. The QP for both frames is 38.
ArrayView<const uint8_t> OneFrameH265Data();
ArrayView<const uint8_t> TwoFramesH265Data();

}  // namespace webrtc

#endif  // VIDEO_CORRUPTION_DETECTION_EVALUATION_UTILS_H_
