/*
 *  Copyright 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */
#include "rtc_base/synchronization/sequence_checker_internal.h"

#include "test/gmock.h"
#include "test/gtest.h"

namespace webrtc {
namespace webrtc_sequence_checker_internal {

TEST(MovableSequenceChecker, LockInOppositeOrders) {
  AutoDetachingSequenceCheckerImpl sequence_checker_1;
  AutoDetachingSequenceCheckerImpl sequence_checker_2;
  // Verify that no lock detector triggers when the order
  // of arguments is swapped for HasSameAttachmentForTesting.
  EXPECT_TRUE(
      sequence_checker_1.HasSameAttachmentForTesting(sequence_checker_2));
  EXPECT_TRUE(
      sequence_checker_2.HasSameAttachmentForTesting(sequence_checker_1));
  // Verify that the same is true for copy assignment
  sequence_checker_2 = sequence_checker_1;
  sequence_checker_1 = sequence_checker_2;
}

}  // namespace webrtc_sequence_checker_internal
}  // namespace webrtc
