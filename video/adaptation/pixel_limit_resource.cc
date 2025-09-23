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
#include <utility>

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
#include "rtc_base/experiments/field_trial_units.h"
#include "rtc_base/logging.h"
#include "rtc_base/task_utils/repeating_task.h"

namespace webrtc {

namespace {

constexpr TimeDelta kResourceUsageCheckIntervalMs = TimeDelta::Seconds(5);

// How to enable the PixelLimitResource:
// --force-fieldtrials=WebRTC-PixelLimitResource/pixels:230400,duration:30s/
//
// If the video size is greater than "pixels" (e.g. 640x360 = 230400), or if
// "pixels" was not specified, PixelLimitResource will, every 5 seconds, signal
// kOveruse. If the video size is less than "pixels", kUnderuse is signalled.
//
// If "duration" is specified, the signal is flipped (kUnderuse is signalled
// instead of kOveruse and vice versa) every specified time interval.
//
// So in the above example, PixelLimitResource will coerce the video to
// "<= 360p" for 30 seconds, then to "> 360p" every 30 seconds, assuming
// adaptation is impacting resolution (e.g. "maintain-framerate" is used).
struct PixelLimitResourceParams {
  static std::optional<PixelLimitResourceParams> Parse(
      const FieldTrialsView& field_trials) {
    std::string params_str = field_trials.Lookup("WebRTC-PixelLimitResource");
    if (params_str.empty()) {
      return std::nullopt;
    }
    PixelLimitResourceParams params;
    ParseFieldTrial({&params.pixels, &params.duration}, params_str);
    return params;
  }

  PixelLimitResourceParams() : pixels("pixels"), duration("duration") {}

  FieldTrialOptional<int> pixels;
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
    RTC_LOG(LS_ERROR) << "Field trial disabled, skipping";
    return nullptr;
  }
  return make_ref_counted<PixelLimitResource>(
      task_queue, input_state_provider, params->pixels.GetOptional(),
      params->duration.GetOptional());
}

PixelLimitResource::PixelLimitResource(
    TaskQueueBase* task_queue,
    VideoStreamInputStateProvider* input_state_provider,
    std::optional<int> pixels,
    std::optional<TimeDelta> duration)
    : task_queue_(task_queue),
      input_state_provider_(input_state_provider),
      pixels_(std::move(pixels)),
      duration_(std::move(duration)) {
  RTC_DCHECK(task_queue_);
  RTC_DCHECK(input_state_provider_);
  RTC_LOG(LS_ERROR)
      << "PixelLimitResource: pixels:" << pixels_.value_or(-1) << ", duration:"
      << duration_.value_or(TimeDelta::Seconds(-1));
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
      if (duration_.has_value()) {
        time_since_prev_inverse_ += kResourceUsageCheckIntervalMs;
        if (time_since_prev_inverse_ >= duration_.value()) {
          inverse_measurement_ = !inverse_measurement_;
          time_since_prev_inverse_ = TimeDelta::Zero();
        }
      }
      if (!listener_) {
        // We don't have a listener so resource adaptation must not be running,
        // try again later.
        return kResourceUsageCheckIntervalMs;
      }
      std::optional<int> frame_size_pixels =
          input_state_provider_->InputState().frame_size_pixels();
      if (!frame_size_pixels.has_value()) {
        // We haven't observed a frame yet so we don't know if it's going to be
        // too big or too small, try again later.
        return kResourceUsageCheckIntervalMs;
      }
      int current_pixels = frame_size_pixels.value();
      int target_pixel_upper_bounds = pixels_.value_or(0);
      // To avoid toggling, we allow any resolutions between
      // `target_pixel_upper_bounds` and video_stream_adapter.h's
      // GetLowerResolutionThan(). This is the pixels we end up if we adapt down
      // from `target_pixel_upper_bounds`.
      int target_pixels_lower_bounds =
          GetLowerResolutionThan(target_pixel_upper_bounds);
      if (current_pixels > target_pixel_upper_bounds) {
        listener_->OnResourceUsageStateMeasured(
            scoped_refptr<Resource>(this),
            !inverse_measurement_ ? ResourceUsageState::kOveruse
                                  : ResourceUsageState::kUnderuse);
      } else if (current_pixels < target_pixels_lower_bounds) {
        listener_->OnResourceUsageStateMeasured(
            scoped_refptr<Resource>(this),
            !inverse_measurement_ ? ResourceUsageState::kUnderuse
                                  : ResourceUsageState::kOveruse);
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
