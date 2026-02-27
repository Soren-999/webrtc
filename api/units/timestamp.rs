// Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
//
// Use of this source code is governed by a BSD-style license
// that can be found in the LICENSE file in the root of the source
// tree. An additional intellectual property rights grant can be found
// in the file PATENTS.  All contributing project authors may
// be found in the AUTHORS file in the root of the source tree.

use cxx::{type_id, ExternType};
use time_delta::TimeDelta;

#[derive(Copy, Clone, Debug, PartialEq, Eq, PartialOrd, Ord)]
#[repr(transparent)]
pub struct Timestamp {
    pub(crate) microseconds: i64,
}

unsafe impl ExternType for Timestamp {
    type Id = type_id!("webrtc::Timestamp");
    type Kind = cxx::kind::Trivial;
}

impl Timestamp {
    pub fn ms(&self) -> i64 {
        self.microseconds / 1000
    }

    pub fn us(&self) -> i64 {
        self.microseconds
    }

    pub fn millis(value: i64) -> Self {
        Self { microseconds: value * 1000 }
    }

    pub fn micros(value: i64) -> Self {
        Self { microseconds: value }
    }
}

#[cxx::bridge(namespace = "webrtc")]
pub mod ffi {
    unsafe extern "C++" {
        include!("api/units/timestamp.h");
        type Timestamp = crate::Timestamp;
    }
}

impl std::ops::Add<TimeDelta> for Timestamp {
    type Output = Self;

    fn add(self, rhs: TimeDelta) -> Self {
        Self { microseconds: self.microseconds + rhs.us() }
    }
}

impl std::ops::AddAssign<TimeDelta> for Timestamp {
    fn add_assign(&mut self, rhs: TimeDelta) {
        self.microseconds += rhs.us();
    }
}

impl std::ops::Sub<TimeDelta> for Timestamp {
    type Output = Self;

    fn sub(self, rhs: TimeDelta) -> Self {
        Self { microseconds: self.microseconds - rhs.us() }
    }
}

impl std::ops::Sub for Timestamp {
    type Output = TimeDelta;

    fn sub(self, rhs: Self) -> TimeDelta {
        TimeDelta::micros(self.microseconds - rhs.microseconds)
    }
}
