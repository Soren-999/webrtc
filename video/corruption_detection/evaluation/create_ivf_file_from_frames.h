/*
 * Copyright 2026 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#ifndef VIDEO_CORRUPTION_DETECTION_EVALUATION_CREATE_IVF_FILE_FROM_FRAMES_H_
#define VIDEO_CORRUPTION_DETECTION_EVALUATION_CREATE_IVF_FILE_FROM_FRAMES_H_

#include <string>

#include "absl/strings/string_view.h"
#include "api/video/video_codec_type.h"
#include "video/corruption_detection/evaluation/test_clip.h"

namespace webrtc {

// The information about the encoded frames. It expects that the frames are
// stored in a folder with the following pattern:
// <path_to_folder>/<prefix><frame_number><suffix>.
//
// E.g. if the folder with path <path_to_folder> contains the following files:
// frm-000000.264, frm-000001.264, frm-000002.264, frm-000003.264
// Then the `path_to_folder` is the folder containing all the frames, the
// `prefix` is "frm-" and the `suffix` is ".264".
//
// Observe that the frame numbers are zero-padded, so that each file names has
// the same length, this is to ensure that the frames are sorted in ascending
// order when lexicographically sorted.
struct FramePaths {
  std::string path_to_folder;
  // The prefix of the frames, e.g "frm-" in the example above.
  std::string prefix;
  // The suffix of the frames, e.g. ".264", in the example above.
  std::string suffix;
};

// Creates an IVF file from the given `frame_paths` at `ivf_file_path`.
// The `ivf_file_path` should have the .ivf extension.
// Returns true if successful, false otherwise.
bool CreateIvfFileFromFrames(VideoCodecType codec_type,
                             const TestClip& clip,
                             const FramePaths& frame_paths,
                             absl::string_view ivf_file_path);

}  // namespace webrtc

#endif  // VIDEO_CORRUPTION_DETECTION_EVALUATION_CREATE_IVF_FILE_FROM_FRAMES_H_
