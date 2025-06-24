#ifndef TEST_VIDEO_QUALITY_CONTROLLER_H_
#define TEST_VIDEO_QUALITY_CONTROLLER_H_

#include <memory>
#include <optional>

#include "api/field_trials_view.h"
#include "api/units/time_delta.h"
#include "api/video/encoded_image.h"
#include "api/video/resolution.h"

namespace webrtc {
namespace test {

class VideoQualityControllerInterface {
 public:
  virtual ~VideoQualityControllerInterface() = default;

  // Keep metrics set restrict to what is potentially available to
  // MediaDirector.
  struct Metrics {
    Resolution capture_resolution;
    Resolution encoded_resolution;
    int encoded_frame_count;
    int dropped_frame_count;
    int encoded_qp_sum;
  };

  virtual std::optional<Resolution> Update(Metrics metrics,
                                           TimeDelta time_passed) = 0;
};

std::unique_ptr<VideoQualityControllerInterface> CreateVideoQualityController(
    const FieldTrialsView& field_trials);

}  // namespace test
}  // namespace webrtc

#endif  // TEST_VIDEO_QUALITY_CONTROLLER_H_