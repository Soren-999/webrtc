/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_CONGESTION_CONTROLLER_GOOG_CC_LOSS_BASED_BWE_H_
#define MODULES_CONGESTION_CONTROLLER_GOOG_CC_LOSS_BASED_BWE_H_

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <utility>

#include "api/field_trials_view.h"
#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "modules/congestion_controller/goog_cc/loss_based_bwe_v2.h"

namespace webrtc {

// Estimates bandwidht available to WebRTC if there is packet loss.
// LossBasedBwe can only ever estimate a rate lower than a current referenece
// estimate. This reference can be either a probe result, a delay based BWE or
// received from the remote Peer.
// The estimate will depend on loss calculated from transport feedback if it
// exist, or (RTCP) receiver report otherwise.
class LossBasedBwe {
 public:
  explicit LossBasedBwe(const FieldTrialsView* field_trials);

  void OnRouteChanged();

  // Called when new transport feedback is received.
  void OnTransportPacketsFeedback(const TransportPacketsFeedback& report,
                                  std::optional<DataRate> acknowledged_bitrate,
                                  bool in_alr);

  // Sets the current max limit the loss based BWE can increase to. The limit
  // can for example be delay based estimate, a remote estimate received through
  // RTCP REMB.
  void SetCurrentMaxLimit(DataRate max_rate) { current_max_limit_ = max_rate; }
  void SetConfiguredMinMaxBitrate(DataRate min_rate, DataRate max_rate);

  // Called when a new loss report (RTCP receiver report) is received.
  void OnPacketLossReport(int64_t packets_lost,
                          int64_t number_of_packets,
                          bool is_in_start_phase,
                          TimeDelta round_trip_time,
                          Timestamp at_time);

  LossBasedState state() const { return current_state_; }
  // Returns nullopt if no estimate is available.
  std::optional<DataRate> estimate() const { return current_estimate_; }

  uint8_t fraction_loss() const { return last_fraction_loss_; }

  bool use_loss_based_bwe_in_startphase() const {
    return loss_based_bandwidth_estimator_v2_->ReadyToUseInStartPhase();
  }

 private:
  static constexpr float kDefaultLowLossThreshold = 0.02f;
  static constexpr float kDefaultHighLossThreshold = 0.1f;
  static constexpr DataRate kDefaultBitrateThreshold = DataRate::Zero();

  // Updates history of min bitrates.
  // After this method returns min_bitrate_history_.front().second contains the
  // min bitrate used during last kBweIncreaseIntervalMs.
  void UpdateMinHistory(Timestamp at_time);

  DataRate CurrentEstimate() const;
  void UpdateCurrentEstimate(DataRate new_estimate, LossBasedState state);

  const FieldTrialsView* field_trials_;
  std::unique_ptr<LossBasedBweV2> loss_based_bandwidth_estimator_v2_;

  DataRate current_max_limit_;
  std::optional<DataRate> current_estimate_;
  LossBasedState current_state_ = LossBasedState::kDelayBasedEstimate;

  int lost_packets_since_last_loss_update_ = 0;
  int expected_packets_since_last_loss_update_ = 0;
  // State variables used before LossBasedBweV2 is ready to be used or if
  // LossBasedBweV2 is disabled.
  std::deque<std::pair<Timestamp, DataRate> > min_bitrate_history_;
  bool has_decreased_since_last_fraction_loss_ = false;
  Timestamp time_last_decrease_ = Timestamp::MinusInfinity();
  float low_loss_threshold_;
  float high_loss_threshold_;
  DataRate bitrate_threshold_;

  Timestamp first_report_time_ = Timestamp::MinusInfinity();
  Timestamp last_loss_feedback_ = Timestamp::MinusInfinity();

  Timestamp last_loss_packet_report_ = Timestamp::MinusInfinity();
  uint8_t last_fraction_loss_ = 0;
  uint8_t last_logged_fraction_loss_ = 0;
};

}  // namespace webrtc
#endif  // MODULES_CONGESTION_CONTROLLER_GOOG_CC_LOSS_BASED_BWE_H_
