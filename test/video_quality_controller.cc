/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "test/video_quality_controller.h"

#include <memory>
#include <optional>

#include "api/field_trials_view.h"
#include "api/units/time_delta.h"
#include "api/video/encoded_image.h"
#include "api/video/resolution.h"
#include "rtc_base/experiments/field_trial_parser.h"
#include "rtc_base/logging.h"
#include "rtc_base/numerics/exp_filter.h"

namespace webrtc {
namespace test {

namespace {

class VideoQualityController : public VideoQualityControllerInterface {
 public:
  explicit VideoQualityController(const FieldTrialsView& field_trials)
      : bad_frame_drop_ratio_("bad_frame_drop_ratio", 0.0),
        good_frame_drop_ratio_("good_frame_drop_ratio", 1.0),
        bad_qp_("bad_qp", 0.0),
        good_qp_("good_qp", 255.0),
        downgrade_throttling_time_("downgrade_throttling_time",
                                   TimeDelta::Seconds(5)),
        upgrade_throttling_time_("upgrade_throttling_time",
                                 TimeDelta::Seconds(5)),
        downgrade_throttling_frames_("downgrade_throttling_frames", 100),
        upgrade_throttling_frames_("upgrade_throttling_frames", 100),
        min_adapted_pixel_count_("min_adapted_pixel_count", 1920 * 1080),
        filtered_qp(0.5f),
        filtered_frame_drop_ratio(0.5f) {
    FieldTrialOptional<double> qp_filter_alpha("qp_filter_alpha", 0.5);
    FieldTrialOptional<double> frame_drop_filter_alpha(
        "frame_drop_filter_alpha", 0.5);
    ParseFieldTrial(
        {&bad_frame_drop_ratio_, &good_frame_drop_ratio_, &bad_qp_, &good_qp_,
         &downgrade_throttling_time_, &upgrade_throttling_time_,
         &downgrade_throttling_frames_, &upgrade_throttling_frames_,
         &min_adapted_pixel_count_, &qp_filter_alpha, &frame_drop_filter_alpha},
        field_trials.Lookup("VideoQualityController"));

    filtered_qp.UpdateBase(qp_filter_alpha.Value());
    filtered_frame_drop_ratio.UpdateBase(frame_drop_filter_alpha.Value());
  }

  // time frames qp_sum qp_avg
  // 10    10    1000   100
  // 11    11    1200   200
  // 12    12    1300   100

  // time frames qp_sum qp_avg
  // 10    10    1000   100
  // 12    12    1300   150
  bool UpdateStatistics(Metrics metrics, TimeDelta time_passed) {
    time_since_last_statistics_update_ += time_passed;
    
    if (last_metrics_) {
      int delta_encoded_frame_count =
          metrics.encoded_frame_count - last_metrics_->encoded_frame_count;
      int delta_dropped_frame_count =
          metrics.dropped_frame_count - last_metrics_->dropped_frame_count;

      // Throttle update.
      if (delta_encoded_frame_count + delta_dropped_frame_count < 30) {
        return false;
      }

      if (time_since_last_statistics_update_ < TimeDelta::Seconds(1)) {
        return false;
      }

      double encoded_qp_avg =
          (metrics.encoded_qp_sum - last_metrics_->encoded_qp_sum) /
          delta_encoded_frame_count;
      statistics_.qp.Apply(/*exp=*/1.0, encoded_qp_avg);

      double frame_drop_ratio =
          delta_dropped_frame_count /
          (delta_encoded_frame_count + delta_dropped_frame_count);
      statistics_.frame_drop_ratio.Apply(/*exp=*/1.0, frame_drop_ratio);
    } else {
      statistics_.qp.Apply(/*exp=*/1.0, metrics.encoded_qp_sum / metrics.encoded_frame_count);
      statistics_.frame_drop_ratio.Apply(/*exp=*/1.0, metrics.dropped_frame_count / (metrics.encoded_frame_count + metrics.dropped_frame_count);
    }

    last_metrics_ = metrics;
    return true;
  }

  // Update() returns either nullopt or recommended resolution.
  std::optional<Resolution> Update(Metrics metrics, TimeDelta time_passed) {
    if (!UpdateStatistics(metrics, time_passed)) {
      return adapted_resolution_;
    }

    time_since_last_adaptation_change_ += time_passed;

    const bool downgrade_allowed =
        time_since_last_adaptation_change_ >= downgrade_throttling_time_.Get();
    
    const bool upgrade_allowed =
        time_since_last_adaptation_change_ >= upgrade_throttling_time_.Get();
    
    if (!downgrade_allowed && !upgrade_allowed) {
      return std::nullopt;
    }

    std::optional<Resolution> adapted_resolution;
    if (statistics_.qp.filtered() >= bad_qp_.Get() ||
        statistics_.frame_drop_ratio.filtered() >= bad_frame_drop_ratio_.Get()) {
      if (!downgrade_allowed) {
        return std::nullopt;
      }

      // TODO: Prevent father downgrade if we are only small % above of the minimum
      // resolution.
      adapted_resolution = Resolution({metrics.encoded_resolution.width / 2,
                                     metrics.encoded_resolution.height / 2});
      if (adapted_resolution.PixelCount() < min_adapted_pixel_count_.Get()) {
        double aspect_ratio = metrics.encoded_resolution.width /
                              metrics.encoded_resolution.height;
        adapted_resolution.height =
            std::sqrt(min_adapted_pixel_count_.Get() / aspect_ratio);
        adapted_resolution.width = adapted_resolution.height * aspect_ratio;
      }
    } else if (statistics_.qp.filtered() <= good_qp_.Get() &&
        statistics_.frame_drop_ratio.filtered() <= good_frame_drop_ratio_.Get()) {
      if (!upgrade_allowed) {
        return std::nullopt;
      }

      Resolution adapted_resolution({metrics.encoded_resolution.width * 2,
                                     metrics.encoded_resolution.height * 2});
      if (adapted_resolution.PixelCount() <
          metrics.capture_resolution.PixelCount() * 0.9) {
        // We are close to the maximum resolution. Just return the max.
        return metrics.capture_resolution;
      }
      return adapted_resolution;
    }

    return std::nullopt;
  }

 private:
  std::optional<Resolution> adapted_resolution_;

  FieldTrialParameter<double> bad_frame_drop_ratio_;
  FieldTrialParameter<double> good_frame_drop_ratio_;
  FieldTrialParameter<double> bad_qp_;
  FieldTrialParameter<double> good_qp_;
  FieldTrialParameter<TimeDelta> downgrade_throttling_time_;
  FieldTrialParameter<TimeDelta> upgrade_throttling_time_;
  FieldTrialParameter<int> downgrade_throttling_frames_;
  FieldTrialParameter<int> upgrade_throttling_frames_;
  FieldTrialParameter<int> min_adapted_pixel_count_;
  
  TimeDelta time_since_last_adaptation_change_ = TimeDelta::Zero();
  TimeDelta time_since_last_statistics_update_ = TimeDelta::Zero();
  //int frames_since_last_resolution_change_ = 0;
  std::optional<Metrics> last_metrics_;

  struct Statistics {
    ExpFilter qp;
    ExpFilter frame_drop_ratio;
  } statistics_;
};
}  // namespace

std::unique_ptr<VideoQualityControllerInterface> CreateVideoQualityController(
    const FieldTrialsView& field_trials) {
  return std::make_unique<VideoQualityController>(field_trials);
}
}  // namespace test
}  // namespace webrtc