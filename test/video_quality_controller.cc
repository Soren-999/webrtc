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
        bad_qp_("bad_qp", 100.0),
        good_qp_("good_qp", 50.0),
        min_pixel_count_("min_pixel_count", 1920 * 1080),
        resolution_downgrade_throttling_time_(
            "resolution_downgrade_throttling_time",
            TimeDelta::Seconds(5)),
        resolution_downgrade_throttling_frames_(
            "resolution_downgrade_throttling_frames",
            300),
        resolution_upgrade_throttling_time_(
            "resolution_upgrade_throttling_time",
            TimeDelta::Seconds(5)),
        resolution_upgrade_throttling_frames_(
            "resolution_upgrade_throttling_frames",
            300),
        statistics_update_throttling_time_("statistics_update_throttling_time",
                                           TimeDelta::Seconds(1)),
        statistics_update_throttling_frames_(
            "statistics_update_throttling_frames",
            30) {
    FieldTrialOptional<double> qp_filter_alpha("qp_filter_alpha", 0.5);
    FieldTrialOptional<double> frame_drop_filter_alpha(
        "frame_drop_filter_alpha", 0.5);
    ParseFieldTrial(
        {&bad_frame_drop_ratio_, &good_frame_drop_ratio_, &bad_qp_, &good_qp_,
         &min_pixel_count_, &resolution_downgrade_throttling_time_,
         &resolution_downgrade_throttling_frames_,
         &resolution_upgrade_throttling_time_,
         &resolution_upgrade_throttling_frames_,
         &statistics_update_throttling_time_,
         &statistics_update_throttling_frames_, &qp_filter_alpha,
         &frame_drop_filter_alpha},
        field_trials.Lookup("VideoQualityController"));

    statistics_.qp.UpdateBase(qp_filter_alpha.Value());
    statistics_.frame_drop_ratio.UpdateBase(frame_drop_filter_alpha.Value());
  }

  void UpdateStatistics(Metrics metrics, TimeDelta time_passed) {
    // TODO: Update alpha dynamically to account for irregular updates.
    time_since_last_statistics_update_ += time_passed;

    if (time_since_last_statistics_update_ <
        statistics_update_throttling_time_.Get()) {
      return;
    }

    if (last_metrics_) {
      int delta_encoded_frame_count =
          metrics.encoded_frame_count - last_metrics_->encoded_frame_count;
      if (delta_encoded_frame_count > 0) {
        double encoded_qp_avg =
            (metrics.encoded_qp_sum - last_metrics_->encoded_qp_sum) /
            delta_encoded_frame_count;
        statistics_.qp.Apply(/*exp=*/1.0, encoded_qp_avg);
      }
    } else if (metrics.encoded_frame_count > 0) {
      statistics_.qp.Apply(
          /*exp=*/1.0, metrics.encoded_qp_sum / metrics.encoded_frame_count);
    }

    last_metrics_ = metrics;
    time_since_last_statistics_update_ = TimeDelta::Zero();
  }

  void UpdateAdaptation(Metrics metrics, TimeDelta time_passed) {
    // Notes:
    // * Encoded resolution can change due to reasons unrelated to quality
    // adaptation. We should probably detect this and reset statistics, and
    // throttling.
    time_since_last_adaptation_change_ += time_passed;

    std::optional<Resolution> adapted_resolution = last_recommended_resolution_;

    if (statistics_.qp.filtered() >= bad_qp_.Get()) {
      if (time_since_last_adaptation_change_ <
          resolution_downgrade_throttling_time_.Get()) {
        return;
      }

      adapted_resolution = Resolution({metrics.encoded_resolution.width / 2,
                                       metrics.encoded_resolution.height / 2});

      if (adapted_resolution->PixelCount() < min_pixel_count_.Get()) {
        double aspect_ratio =
            static_cast<double>(metrics.encoded_resolution.width) /
            metrics.encoded_resolution.height;
        adapted_resolution->height =
            std::sqrt(min_pixel_count_.Get() / aspect_ratio);
        adapted_resolution->width = adapted_resolution->height * aspect_ratio;
      }
    } else if (statistics_.qp.filtered() <= good_qp_.Get()) {
      if (time_since_last_adaptation_change_ <
          resolution_upgrade_throttling_time_.Get()) {
        return;
      }

      adapted_resolution = Resolution({metrics.encoded_resolution.width * 2,
                                       metrics.encoded_resolution.height * 2});
      if (adapted_resolution->PixelCount() >
          metrics.capture_resolution.PixelCount() * 0.9) {
        // We are close to the maximum resolution. Just return the max.
        adapted_resolution = metrics.capture_resolution;
      }
    }

    if (adapted_resolution != last_recommended_resolution_) {
      last_recommended_resolution_ = adapted_resolution;
      time_since_last_adaptation_change_ = TimeDelta::Zero();
    }
  }

  // Update() returns either nullopt or recommended resolution.
  std::optional<Resolution> Update(Metrics metrics, TimeDelta time_passed) {
    UpdateStatistics(metrics, time_passed);
    UpdateAdaptation(metrics, time_passed);
    return last_recommended_resolution_;
  }

 private:
  std::optional<Resolution> last_recommended_resolution_;

  FieldTrialParameter<double> bad_frame_drop_ratio_;
  FieldTrialParameter<double> good_frame_drop_ratio_;
  FieldTrialParameter<double> bad_qp_;
  FieldTrialParameter<double> good_qp_;
  FieldTrialParameter<int> min_pixel_count_;
  FieldTrialParameter<TimeDelta> resolution_downgrade_throttling_time_;
  FieldTrialParameter<int> resolution_downgrade_throttling_frames_;
  FieldTrialParameter<TimeDelta> resolution_upgrade_throttling_time_;
  FieldTrialParameter<int> resolution_upgrade_throttling_frames_;
  FieldTrialParameter<TimeDelta> statistics_update_throttling_time_;
  FieldTrialParameter<int> statistics_update_throttling_frames_;

  TimeDelta time_since_last_adaptation_change_ = TimeDelta::Zero();
  TimeDelta time_since_last_statistics_update_ = TimeDelta::Zero();
  // int frames_since_last_resolution_change_ = 0;
  std::optional<Metrics> last_metrics_;

  struct Statistics {
    ExpFilter qp = ExpFilter(/*alpha=*/0.5f);
    ExpFilter frame_drop_ratio = ExpFilter(/*alpha=*/0.5f);
  } statistics_;
};
}  // namespace

std::unique_ptr<VideoQualityControllerInterface> CreateVideoQualityController(
    const FieldTrialsView& field_trials) {
  return std::make_unique<VideoQualityController>(field_trials);
}
}  // namespace test
}  // namespace webrtc