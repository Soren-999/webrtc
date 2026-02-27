// Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the LICENSE file in the root of the source
// tree. An additional intellectual property rights grant can be found
// in the file PATENTS.  All contributing project authors may
// be found in the AUTHORS file in the root of the source tree.

use cxx::{type_id, ExternType};

#[derive(Copy, Clone, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(transparent)]
pub struct TimeDelta {
    pub(crate) microseconds: i64,
}

unsafe impl ExternType for TimeDelta {
    type Id = type_id!("webrtc::TimeDelta");
    type Kind = cxx::kind::Trivial;
}

impl TimeDelta {
    pub fn ms(&self) -> i64 {
        self.microseconds / 1000
    }

    pub fn us(&self) -> i64 {
        self.microseconds
    }

    pub fn millis(value: i64) -> Self {
        Self { microseconds: value * 1000 }
    }
}

#[cxx::bridge(namespace = "webrtc")]
pub mod ffi {
    unsafe extern "C++" {
        include!("api/units/time_delta.h");
        type TimeDelta = crate::TimeDelta;
    }
}
