/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef API_VIDEO_CODECS_VIDEO_ENCODER_BUILDERS_H_
#define API_VIDEO_CODECS_VIDEO_ENCODER_BUILDERS_H_

#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "api/units/data_rate.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "api/video/resolution.h"
#include "api/video/video_frame_buffer.h"
#include "api/video_codecs/video_codec.h"
#include "api/video_codecs/video_encoder_factory_interface.h"
#include "api/video_codecs/video_encoder_interface.h"
#include "api/video_codecs/video_encoding_general.h"
#include "rtc_base/numerics/rational.h"

namespace webrtc {

class FrameEncodeSettingsBuilder {
 public:
  FrameEncodeSettingsBuilder() = default;

  FrameEncodeSettingsBuilder& SetRateOptions(
      std::variant<VideoEncoderInterface::FrameEncodeSettings::Cqp,
                   VideoEncoderInterface::FrameEncodeSettings::Cbr>
          rate_options) {
    settings_.set_rate_options(std::move(rate_options));
    return *this;
  }

  FrameEncodeSettingsBuilder& SetCqpRateOptions(int target_qp) {
    settings_.set_rate_options(VideoEncoderInterface::FrameEncodeSettings::Cqp{
        .target_qp = target_qp});
    return *this;
  }

  FrameEncodeSettingsBuilder& SetCbrRateOptions(TimeDelta duration,
                                                DataRate target_bitrate) {
    settings_.set_rate_options(VideoEncoderInterface::FrameEncodeSettings::Cbr{
        .duration = duration, .target_bitrate = target_bitrate});
    return *this;
  }

  FrameEncodeSettingsBuilder& SetFrameType(
      VideoEncoderInterface::FrameType frame_type) {
    settings_.set_frame_type(frame_type);
    return *this;
  }

  FrameEncodeSettingsBuilder& SetTemporalId(int temporal_id) {
    settings_.set_temporal_id(temporal_id);
    return *this;
  }

  FrameEncodeSettingsBuilder& SetSpatialId(int spatial_id) {
    settings_.set_spatial_id(spatial_id);
    return *this;
  }

  FrameEncodeSettingsBuilder& SetResolution(Resolution resolution) {
    settings_.set_resolution(resolution);
    return *this;
  }

  FrameEncodeSettingsBuilder& SetReferenceBuffers(
      std::vector<int> reference_buffers) {
    settings_.set_reference_buffers(std::move(reference_buffers));
    return *this;
  }

  FrameEncodeSettingsBuilder& SetUpdateBuffer(
      std::optional<int> update_buffer) {
    settings_.set_update_buffer(update_buffer);
    return *this;
  }

  FrameEncodeSettingsBuilder& SetEffortLevel(int effort_level) {
    settings_.set_effort_level(effort_level);
    return *this;
  }

  FrameEncodeSettingsBuilder& SetFrameOutput(
      std::unique_ptr<VideoEncoderInterface::FrameOutput> frame_output) {
    settings_.set_frame_output(std::move(frame_output));
    return *this;
  }

  VideoEncoderInterface::FrameEncodeSettings Build() {
    return std::move(settings_);
  }

 private:
  VideoEncoderInterface::FrameEncodeSettings settings_;
};

class TemporalUnitSettingsBuilder {
 public:
  TemporalUnitSettingsBuilder() = default;

  TemporalUnitSettingsBuilder& SetContentHint(VideoCodecMode content_hint) {
    settings_.set_content_hint(content_hint);
    return *this;
  }

  TemporalUnitSettingsBuilder& SetPresentationTimestamp(
      Timestamp presentation_timestamp) {
    settings_.set_presentation_timestamp(presentation_timestamp);
    return *this;
  }

  VideoEncoderInterface::TemporalUnitSettings Build() { return settings_; }

 private:
  VideoEncoderInterface::TemporalUnitSettings settings_;
};

class StaticEncoderSettingsBuilder {
 public:
  StaticEncoderSettingsBuilder() = default;

  StaticEncoderSettingsBuilder& SetMaxEncodeDimensions(
      Resolution max_encode_dimensions) {
    settings_.set_max_encode_dimensions(max_encode_dimensions);
    return *this;
  }

  StaticEncoderSettingsBuilder& SetEncodingFormat(
      EncodingFormat encoding_format) {
    settings_.set_encoding_format(encoding_format);
    return *this;
  }

  StaticEncoderSettingsBuilder& SetRcMode(
      std::variant<VideoEncoderFactoryInterface::StaticEncoderSettings::Cqp,
                   VideoEncoderFactoryInterface::StaticEncoderSettings::Cbr>
          rc_mode) {
    settings_.set_rc_mode(std::move(rc_mode));
    return *this;
  }

  StaticEncoderSettingsBuilder& SetCqpRcMode() {
    settings_.set_rc_mode(
        VideoEncoderFactoryInterface::StaticEncoderSettings::Cqp());
    return *this;
  }

  StaticEncoderSettingsBuilder& SetCbrRcMode(TimeDelta max_buffer_size,
                                             TimeDelta target_buffer_size) {
    settings_.set_rc_mode(
        VideoEncoderFactoryInterface::StaticEncoderSettings::Cbr{
            .max_buffer_size = max_buffer_size,
            .target_buffer_size = target_buffer_size});
    return *this;
  }

  StaticEncoderSettingsBuilder& SetMaxNumberOfThreads(
      int max_number_of_threads) {
    settings_.set_max_number_of_threads(max_number_of_threads);
    return *this;
  }

  VideoEncoderFactoryInterface::StaticEncoderSettings Build() {
    return settings_;
  }

 private:
  VideoEncoderFactoryInterface::StaticEncoderSettings settings_;
};

class PredictionConstraintsBuilder {
 public:
  PredictionConstraintsBuilder() = default;

  PredictionConstraintsBuilder& SetNumBuffers(int num_buffers) {
    constraints_.set_num_buffers(num_buffers);
    return *this;
  }

  PredictionConstraintsBuilder& SetMaxReferences(int max_references) {
    constraints_.set_max_references(max_references);
    return *this;
  }

  PredictionConstraintsBuilder& SetMaxTemporalLayers(int max_temporal_layers) {
    constraints_.set_max_temporal_layers(max_temporal_layers);
    return *this;
  }

  PredictionConstraintsBuilder& SetBufferSpaceType(
      VideoEncoderFactoryInterface::Capabilities::PredictionConstraints::
          BufferSpaceType buffer_space_type) {
    constraints_.set_buffer_space_type(buffer_space_type);
    return *this;
  }

  PredictionConstraintsBuilder& SetMaxSpatialLayers(int max_spatial_layers) {
    constraints_.set_max_spatial_layers(max_spatial_layers);
    return *this;
  }

  PredictionConstraintsBuilder& SetScalingFactors(
      std::vector<Rational> scaling_factors) {
    constraints_.set_scaling_factors(std::move(scaling_factors));
    return *this;
  }

  PredictionConstraintsBuilder& SetSupportedFrameTypes(
      std::vector<VideoEncoderInterface::FrameType> supported_frame_types) {
    constraints_.set_supported_frame_types(std::move(supported_frame_types));
    return *this;
  }

  VideoEncoderFactoryInterface::Capabilities::PredictionConstraints Build() {
    return constraints_;
  }

 private:
  VideoEncoderFactoryInterface::Capabilities::PredictionConstraints
      constraints_;
};

class InputConstraintsBuilder {
 public:
  InputConstraintsBuilder() = default;

  InputConstraintsBuilder& SetMin(Resolution min) {
    constraints_.set_min(min);
    return *this;
  }

  InputConstraintsBuilder& SetMax(Resolution max) {
    constraints_.set_max(max);
    return *this;
  }

  InputConstraintsBuilder& SetPixelAlignment(int pixel_alignment) {
    constraints_.set_pixel_alignment(pixel_alignment);
    return *this;
  }

  InputConstraintsBuilder& SetInputFormats(
      std::vector<VideoFrameBuffer::Type> input_formats) {
    constraints_.set_input_formats(std::move(input_formats));
    return *this;
  }

  VideoEncoderFactoryInterface::Capabilities::InputConstraints Build() {
    return constraints_;
  }

 private:
  VideoEncoderFactoryInterface::Capabilities::InputConstraints constraints_;
};

class BitrateControlBuilder {
 public:
  BitrateControlBuilder() = default;

  BitrateControlBuilder& SetQpRange(std::pair<int, int> qp_range) {
    bitrate_control_.set_qp_range(qp_range);
    return *this;
  }

  BitrateControlBuilder& SetRcModes(
      std::vector<VideoEncoderFactoryInterface::RateControlMode> rc_modes) {
    bitrate_control_.set_rc_modes(std::move(rc_modes));
    return *this;
  }

  VideoEncoderFactoryInterface::Capabilities::BitrateControl Build() {
    return bitrate_control_;
  }

 private:
  VideoEncoderFactoryInterface::Capabilities::BitrateControl bitrate_control_;
};

class PerformanceBuilder {
 public:
  PerformanceBuilder() = default;

  PerformanceBuilder& SetEncodeOnCallingThread(bool encode_on_calling_thread) {
    performance_.set_encode_on_calling_thread(encode_on_calling_thread);
    return *this;
  }

  PerformanceBuilder& SetMinMaxEffortLevel(
      std::pair<int, int> min_max_effort_level) {
    performance_.set_min_max_effort_level(min_max_effort_level);
    return *this;
  }

  VideoEncoderFactoryInterface::Capabilities::Performance Build() {
    return performance_;
  }

 private:
  VideoEncoderFactoryInterface::Capabilities::Performance performance_;
};

class CapabilitiesBuilder {
 public:
  CapabilitiesBuilder() = default;

  class PredictionConstraintsBuilderNested {
   public:
    explicit PredictionConstraintsBuilderNested(CapabilitiesBuilder* parent)
        : parent_(parent) {}

    PredictionConstraintsBuilderNested& SetNumBuffers(int num_buffers) {
      builder_.SetNumBuffers(num_buffers);
      return *this;
    }

    PredictionConstraintsBuilderNested& SetMaxReferences(int max_references) {
      builder_.SetMaxReferences(max_references);
      return *this;
    }

    PredictionConstraintsBuilderNested& SetMaxTemporalLayers(
        int max_temporal_layers) {
      builder_.SetMaxTemporalLayers(max_temporal_layers);
      return *this;
    }

    PredictionConstraintsBuilderNested& SetBufferSpaceType(
        VideoEncoderFactoryInterface::Capabilities::PredictionConstraints::
            BufferSpaceType buffer_space_type) {
      builder_.SetBufferSpaceType(buffer_space_type);
      return *this;
    }

    PredictionConstraintsBuilderNested& SetMaxSpatialLayers(
        int max_spatial_layers) {
      builder_.SetMaxSpatialLayers(max_spatial_layers);
      return *this;
    }

    PredictionConstraintsBuilderNested& SetScalingFactors(
        std::vector<Rational> scaling_factors) {
      builder_.SetScalingFactors(std::move(scaling_factors));
      return *this;
    }

    PredictionConstraintsBuilderNested& SetSupportedFrameTypes(
        std::vector<VideoEncoderInterface::FrameType> supported_frame_types) {
      builder_.SetSupportedFrameTypes(std::move(supported_frame_types));
      return *this;
    }

    CapabilitiesBuilder& Build() {
      parent_->SetPredictionConstraints(builder_.Build());
      return *parent_;
    }

   private:
    CapabilitiesBuilder* parent_;
    PredictionConstraintsBuilder builder_;
  };

  class InputConstraintsBuilderNested {
   public:
    explicit InputConstraintsBuilderNested(CapabilitiesBuilder* parent)
        : parent_(parent) {}

    InputConstraintsBuilderNested& SetMin(Resolution min) {
      builder_.SetMin(min);
      return *this;
    }

    InputConstraintsBuilderNested& SetMax(Resolution max) {
      builder_.SetMax(max);
      return *this;
    }

    InputConstraintsBuilderNested& SetPixelAlignment(int pixel_alignment) {
      builder_.SetPixelAlignment(pixel_alignment);
      return *this;
    }

    InputConstraintsBuilderNested& SetInputFormats(
        std::vector<VideoFrameBuffer::Type> input_formats) {
      builder_.SetInputFormats(std::move(input_formats));
      return *this;
    }

    CapabilitiesBuilder& Build() {
      parent_->SetInputConstraints(builder_.Build());
      return *parent_;
    }

   private:
    CapabilitiesBuilder* parent_;
    InputConstraintsBuilder builder_;
  };

  class BitrateControlBuilderNested {
   public:
    explicit BitrateControlBuilderNested(CapabilitiesBuilder* parent)
        : parent_(parent) {}

    BitrateControlBuilderNested& SetQpRange(std::pair<int, int> qp_range) {
      builder_.SetQpRange(qp_range);
      return *this;
    }

    BitrateControlBuilderNested& SetRcModes(
        std::vector<VideoEncoderFactoryInterface::RateControlMode> rc_modes) {
      builder_.SetRcModes(std::move(rc_modes));
      return *this;
    }

    CapabilitiesBuilder& Build() {
      parent_->SetBitrateControl(builder_.Build());
      return *parent_;
    }

   private:
    CapabilitiesBuilder* parent_;
    BitrateControlBuilder builder_;
  };

  class PerformanceBuilderNested {
   public:
    explicit PerformanceBuilderNested(CapabilitiesBuilder* parent)
        : parent_(parent) {}

    PerformanceBuilderNested& SetEncodeOnCallingThread(
        bool encode_on_calling_thread) {
      builder_.SetEncodeOnCallingThread(encode_on_calling_thread);
      return *this;
    }

    PerformanceBuilderNested& SetMinMaxEffortLevel(
        std::pair<int, int> min_max_effort_level) {
      builder_.SetMinMaxEffortLevel(min_max_effort_level);
      return *this;
    }

    CapabilitiesBuilder& Build() {
      parent_->SetPerformance(builder_.Build());
      return *parent_;
    }

   private:
    CapabilitiesBuilder* parent_;
    PerformanceBuilder builder_;
  };

  PredictionConstraintsBuilderNested WithPredictionConstraints() {
    return PredictionConstraintsBuilderNested(this);
  }

  InputConstraintsBuilderNested WithInputConstraints() {
    return InputConstraintsBuilderNested(this);
  }

  BitrateControlBuilderNested WithBitrateControl() {
    return BitrateControlBuilderNested(this);
  }

  PerformanceBuilderNested WithPerformance() {
    return PerformanceBuilderNested(this);
  }

  CapabilitiesBuilder& SetPredictionConstraints(
      VideoEncoderFactoryInterface::Capabilities::PredictionConstraints
          prediction_constraints) {
    capabilities_.set_prediction_constraints(std::move(prediction_constraints));
    return *this;
  }

  CapabilitiesBuilder& SetInputConstraints(
      VideoEncoderFactoryInterface::Capabilities::InputConstraints
          input_constraints) {
    capabilities_.set_input_constraints(std::move(input_constraints));
    return *this;
  }

  CapabilitiesBuilder& SetEncodingFormats(
      std::vector<EncodingFormat> encoding_formats) {
    capabilities_.set_encoding_formats(std::move(encoding_formats));
    return *this;
  }

  CapabilitiesBuilder& SetBitrateControl(
      VideoEncoderFactoryInterface::Capabilities::BitrateControl
          bitrate_control) {
    capabilities_.set_bitrate_control(std::move(bitrate_control));
    return *this;
  }

  CapabilitiesBuilder& SetPerformance(
      VideoEncoderFactoryInterface::Capabilities::Performance performance) {
    capabilities_.set_performance(std::move(performance));
    return *this;
  }

  VideoEncoderFactoryInterface::Capabilities Build() { return capabilities_; }

 private:
  VideoEncoderFactoryInterface::Capabilities capabilities_;
};

}  // namespace webrtc

#endif  // API_VIDEO_CODECS_VIDEO_ENCODER_BUILDERS_H_
