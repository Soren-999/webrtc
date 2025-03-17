/*
 *  Copyright 2024 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

chromium::import! {
    "//rtc_base:rust_example";
}
use rust_example::add;
#[test]
fn test_add() {
    assert_eq!(add(5, 7), 12)
}
