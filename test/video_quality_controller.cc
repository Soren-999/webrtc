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
      : bad_frame_drop_ratio_("bad_frame_drop_ratio", 0.5),
        good_frame_drop_ratio_("good_frame_drop_ratio", 0.1),
        bad_qp_("bad_qp", 100.0),
        good_qp_("good_qp", 50.0),
        min_pixel_count_("min_pixel_count", 1920 * 1080),
        resolution_update_throttling_time_("resolution_update_throttling_time",
                                           TimeDelta::Seconds(5)),
        resolution_update_throttling_frames_(
            "resolution_update_throttling_frames",
            300),
        statistics_update_throttling_time_("statistics_update_throttling_time",
                                           TimeDelta::Seconds(1)),
        statistics_update_throttling_frames_(
            "statistics_update_throttling_frames",
            30),
        qp_filter_base_("qp_filter_base", 0.7),
        frame_drop_ratio_filter_base_("frame_drop_ratio_filter_base", 0.7) {
    ParseFieldTrial(
        {&bad_frame_drop_ratio_, &good_frame_drop_ratio_, &bad_qp_, &good_qp_,
         &min_pixel_count_, &resolution_update_throttling_time_,
         &resolution_update_throttling_frames_,
         &statistics_update_throttling_time_,
         &statistics_update_throttling_frames_, &qp_filter_base_,
         &frame_drop_ratio_filter_base_},
        field_trials.Lookup("VideoQualityController"));

    statistics_.qp.UpdateBase(qp_filter_base_.Get());
    statistics_.qp.Apply(/*exp=*/1.0,
                         /*sample=*/(bad_qp_.Get() + good_qp_.Get()) / 2);

    statistics_.frame_drop_ratio.UpdateBase(
        frame_drop_ratio_filter_base_.Get());
    statistics_.frame_drop_ratio.Apply(
        /*exp=*/1.0,
        /*sample=*/(bad_frame_drop_ratio_.Get() +
                    good_frame_drop_ratio_.Get()) /
            2);
  }

  void UpdateStatistics(Metrics metrics, TimeDelta time_passed) {
    // Throttle statistics update to emulate latency we will have if the quality
    // controller is placed at a high level, like app or even backend.
    time_since_last_statistics_update_ += time_passed;

    if (time_since_last_statistics_update_ <
        statistics_update_throttling_time_.Get()) {
      return;
    }

    if (last_metrics_) {
      const int delta_encoded_frame_count =
          metrics.encoded_frame_count - last_metrics_->encoded_frame_count;
      if (delta_encoded_frame_count > 0) {
        double encoded_qp_avg =
            (metrics.encoded_qp_sum - last_metrics_->encoded_qp_sum) /
            static_cast<double>(delta_encoded_frame_count);
        statistics_.qp.Apply(
            time_since_last_statistics_update_.seconds<double>(),
            encoded_qp_avg);
      }

      const int delta_dropped_frame_count =
          metrics.dropped_frame_count - last_metrics_->dropped_frame_count;
      if (delta_encoded_frame_count > 0 || delta_dropped_frame_count > 0) {
        statistics_.frame_drop_ratio.Apply(
            time_since_last_statistics_update_.seconds<double>(),
            static_cast<double>(delta_dropped_frame_count) /
                (delta_encoded_frame_count + delta_dropped_frame_count));
      }
    } else if (metrics.encoded_frame_count > 0) {
      statistics_.qp.Apply(
          time_since_last_statistics_update_.seconds<double>(),
          metrics.encoded_qp_sum /
              static_cast<double>(metrics.encoded_frame_count));

      statistics_.frame_drop_ratio.Apply(
          time_since_last_statistics_update_.seconds<double>(),
          static_cast<double>(metrics.dropped_frame_count) /
              (metrics.encoded_frame_count + metrics.dropped_frame_count));
    }

    last_metrics_ = metrics;
    time_since_last_statistics_update_ = TimeDelta::Zero();
  }

  void UpdateAdaptation(Metrics metrics, TimeDelta time_passed) {
    // Notes:
    // * Encoded resolution can change due to reasons unrelated to quality
    // adaptation. We should probably detect this and reset statistics, and
    // throttling.
    time_since_last_resolution_change_ += time_passed;

    if (time_since_last_resolution_change_ <
        resolution_update_throttling_time_.Get()) {
      return;
    }

    std::optional<Resolution> adapted_resolution = last_recommended_resolution_;

    if (statistics_.qp.filtered() >= bad_qp_.Get() ||
        statistics_.frame_drop_ratio.filtered() >=
            bad_frame_drop_ratio_.Get()) {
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
    } else if (statistics_.qp.filtered() <= good_qp_.Get() &&
               statistics_.frame_drop_ratio.filtered() <=
                   good_frame_drop_ratio_.Get()) {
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
      time_since_last_resolution_change_ = TimeDelta::Zero();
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
  FieldTrialParameter<TimeDelta> resolution_update_throttling_time_;
  FieldTrialParameter<int> resolution_update_throttling_frames_;
  FieldTrialParameter<TimeDelta> statistics_update_throttling_time_;
  FieldTrialParameter<int> statistics_update_throttling_frames_;
  FieldTrialParameter<double> qp_filter_base_;
  FieldTrialParameter<double> frame_drop_ratio_filter_base_;

  TimeDelta time_since_last_resolution_change_ = TimeDelta::Zero();
  TimeDelta time_since_last_statistics_update_ = TimeDelta::Zero();
  // int frames_since_last_resolution_change_ = 0;
  std::optional<Metrics> last_metrics_;

  struct Statistics {
    ExpFilter qp = ExpFilter(/*alpha=*/0.7f);
    ExpFilter frame_drop_ratio = ExpFilter(/*alpha=*/0.7f);
  } statistics_;
};
}  // namespace

std::unique_ptr<VideoQualityControllerInterface> CreateVideoQualityController(
    const FieldTrialsView& field_trials) {
  return std::make_unique<VideoQualityController>(field_trials);
}
}  // namespace test
}  // namespace webrtc