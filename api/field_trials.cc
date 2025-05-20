/*
 *  Copyright (c) 2020 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/field_trials.h"

#include <memory>
#include <string>
#include <utility>

#include "absl/base/nullability.h"
#include "absl/memory/memory.h"
#include "absl/strings/string_view.h"
#include "rtc_base/checks.h"
#include "rtc_base/containers/flat_map.h"

namespace webrtc {
namespace {

bool Parse(absl::string_view s,
           flat_map<std::string, std::string>& key_value_map) {
  while (!s.empty()) {
    absl::string_view::size_type separator_pos = s.find('/');
    if (separator_pos == absl::string_view::npos) {
      // Missing separator '/' after field trial key.
      return false;
    }
    if (separator_pos == 0) {
      // Field trial key cannot be empty.
      return false;
    }
    absl::string_view key = s.substr(0, separator_pos);
    s.remove_prefix(separator_pos + 1);

    if (s.empty()) {
      // Missing value after field trial key. String ended.
      return false;
    }
    separator_pos = s.find('/');
    if (separator_pos == absl::string_view::npos) {
      // Missing terminating '/' in field trial string.
      return false;
    }
    if (separator_pos == 0) {
      // Field trial value cannot be empty.
      return false;
    }
    absl::string_view value = s.substr(0, separator_pos);
    s.remove_prefix(separator_pos + 1);

    auto [it, inserted] = key_value_map.emplace(key, value);
    if (!inserted && it->second != value) {
      // Duplicate trials with different values is not fine.
      return false;
    }
  }
  return true;
}

}  // namespace

absl_nullable std::unique_ptr<FieldTrials> FieldTrials::Create(
    absl::string_view s) {
  flat_map<std::string, std::string> key_value_map;
  if (!Parse(s, key_value_map)) {
    return nullptr;
  }
  // Using `new` to access a private constructor.
  return absl::WrapUnique(new FieldTrials(std::move(key_value_map)));
}

FieldTrials::FieldTrials(absl::string_view s) {
  RTC_CHECK(Parse(s, key_value_map_));
}

void FieldTrials::Merge(const FieldTrials& other) {
  for (const auto& [key, value] : other.key_value_map_) {
    key_value_map_.insert_or_assign(key, value);
  }
}

void FieldTrials::Set(absl::string_view key, absl::string_view value) {
  RTC_CHECK(!key.empty());
  RTC_CHECK_EQ(key.find('/'), absl::string_view::npos);
  RTC_CHECK_EQ(value.find('/'), absl::string_view::npos);
  if (value.empty()) {
    key_value_map_.erase(key);
  } else {
    key_value_map_.insert_or_assign(key, value);
  }
}

std::string FieldTrials::GetValue(absl::string_view key) const {
  auto it = key_value_map_.find(key);
  if (it != key_value_map_.end()) {
    return it->second;
  }

  return "";
}

}  // namespace webrtc
