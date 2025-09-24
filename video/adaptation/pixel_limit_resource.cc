/*
 *  Copyright 2020 The WebRTC Project Authors. All rights reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "video/adaptation/pixel_limit_resource.h"

#include <optional>

#include "api/adaptation/resource.h"
#include "api/make_ref_counted.h"
#include "api/scoped_refptr.h"
#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_base.h"
#include "api/units/time_delta.h"
#include "call/adaptation/video_stream_adapter.h"
#include "call/adaptation/video_stream_input_state_provider.h"
#include "rtc_base/checks.h"
#include "rtc_base/experiments/field_trial_parser.h"
#include "rtc_base/logging.h"
#include "rtc_base/task_utils/repeating_task.h"

namespace webrtc {

namespace {

constexpr TimeDelta kResourceUsageCheckIntervalMs = TimeDelta::Seconds(1);

// How to enable the PixelLimitResource, example:
// --force-fieldtrials=WebRTC-PixelLimitResource/target_pixels:230400,duration:5s/
//
// "target_pixels" is the encoder input video size (e.g. 640x360 = 230400) that
// the PixelLimitResource will try to achieve by signaling kOveruse or kUnderuse
// whenever the current input pixel count is too high or too low relative to
// this. If not specified, the default "pixels" target is 0, meaning "always
// signal kOveruse".
//
// If "duration" is specified, then PixelLimitResource will turn "on" and "off"
// every <duration> amount of time. By turning "off" we mean that it will
// repeatedly signal kUnderuse as to remove any existing adaptation pressure.
// If not specified the PixelLimitResource is always "on".
struct PixelLimitResourceParams {
  static std::optional<PixelLimitResourceParams> Parse(
      const FieldTrialsView& field_trials) {
    std::string params_str = field_trials.Lookup("WebRTC-PixelLimitResource");
    if (params_str.empty()) {
      return std::nullopt;
    }
    PixelLimitResourceParams params;
    ParseFieldTrial({&params.target_pixels, &params.duration}, params_str);
    return params;
  }

  PixelLimitResourceParams() : target_pixels("target_pixels"), duration("duration") {}

  FieldTrialOptional<int> target_pixels;
  FieldTrialOptional<TimeDelta> duration;
};

}  // namespace

// static
scoped_refptr<PixelLimitResource> PixelLimitResource::CreateIfFieldTrialEnabled(
    const FieldTrialsView& field_trials,
    TaskQueueBase* task_queue,
    VideoStreamInputStateProvider* input_state_provider) {
  std::optional<PixelLimitResourceParams> params =
      PixelLimitResourceParams::Parse(field_trials);
  if (!params.has_value()) {
    return nullptr;
  }
  auto pixel_limit_resource = make_ref_counted<PixelLimitResource>(
      task_queue, input_state_provider,
      params->target_pixels.GetOptional().value_or(0),
      params->duration.GetOptional());
  // For logging purposes missing value is represented by -1.
  RTC_LOG(LS_INFO)
      << "Running with PixelLimitResource {target_pixels:"
      << params->target_pixels.GetOptional().value_or(-1) << ", duration:"
      << params->duration.GetOptional().value_or(TimeDelta::Seconds(-1)) << "}";
  return pixel_limit_resource;
}

PixelLimitResource::PixelLimitResource(
    TaskQueueBase* task_queue,
    VideoStreamInputStateProvider* input_state_provider,
    int target_pixels,
    std::optional<TimeDelta> duration)
    : task_queue_(task_queue),
      input_state_provider_(input_state_provider),
      target_pixels_(target_pixels),
      duration_(duration),
      is_enabled_(true),
      time_since_last_toggle_(TimeDelta::Zero()) {
  RTC_DCHECK(task_queue_);
  RTC_DCHECK(input_state_provider_);
}

PixelLimitResource::~PixelLimitResource() {
  RTC_DCHECK(!listener_);
  RTC_DCHECK(!repeating_task_.Running());
}

void PixelLimitResource::SetResourceListener(ResourceListener* listener) {
  RTC_DCHECK_RUN_ON(task_queue_);
  listener_ = listener;
  if (listener_) {
    repeating_task_.Stop();
    repeating_task_ = RepeatingTaskHandle::Start(task_queue_, [&] {
      RTC_DCHECK_RUN_ON(task_queue_);
      // Maybe toggle "on" or "off".
      if (duration_.has_value()) {
        time_since_last_toggle_ += kResourceUsageCheckIntervalMs;
        if (time_since_last_toggle_ >= duration_.value()) {
          is_enabled_ = !is_enabled_;
          RTC_LOG(LS_ERROR)
              << "PixelLimitResource toggled " << (is_enabled_ ? "on" : "off");
          time_since_last_toggle_ = TimeDelta::Zero();
        }
      }
      if (!listener_) {
        // We don't have a listener so resource adaptation must not be running,
        // try again later.
        return kResourceUsageCheckIntervalMs;
      }
      if (!is_enabled_) {
        // When "disabled", we always signal kUnderuse to avoid this resource
        // having any future influence on adaptation (until turned "on" again).
        listener_->OnResourceUsageStateMeasured(scoped_refptr<Resource>(this),
                                                ResourceUsageState::kUnderuse);
        return kResourceUsageCheckIntervalMs;
      }
      // When "enabled", we try to influence the input pixels to gravitate
      // towards our `target_pixels_`. Achieving the target is never guaranteed
      // since other resources could influence adaptation.
      std::optional<int> current_pixels =
          input_state_provider_->InputState().frame_size_pixels();
      if (!current_pixels.has_value()) {
        // We haven't observed a frame yet so we don't know if it's going to be
        // too big or too small, try again later.
        return kResourceUsageCheckIntervalMs;
      }
      // To avoid toggling, we allow any resolutions between `target_pixels_`
      // `target_pixels_lower_bounds_`, which is the number of pixels we expect
      // to end up with if we adapt down from `target_pixels_`.
      int target_pixels_lower_bounds = GetLowerResolutionThan(target_pixels_);
      if (*current_pixels > target_pixels_) {
        listener_->OnResourceUsageStateMeasured(scoped_refptr<Resource>(this),
                                                ResourceUsageState::kOveruse);
      } else if (*current_pixels < target_pixels_lower_bounds) {
        listener_->OnResourceUsageStateMeasured(scoped_refptr<Resource>(this),
                                                ResourceUsageState::kUnderuse);
      }
      return kResourceUsageCheckIntervalMs;
    });
  } else {
    repeating_task_.Stop();
  }
  // The task must be running if we have a listener.
  RTC_DCHECK(repeating_task_.Running() || !listener_);
}

}  // namespace webrtc
