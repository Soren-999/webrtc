/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/congestion_controller/scream/test/cc_feedback_generator.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "absl/functional/any_invocable.h"
#include "api/test/simulated_network.h"
#include "api/transport/ecn_marking.h"
#include "api/transport/network_types.h"
#include "api/units/data_rate.h"
#include "api/units/data_size.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/logging.h"
#include "system_wrappers/include/clock.h"
#include "test/gtest.h"
#include "test/network/simulated_network.h"

namespace webrtc {
namespace {

PacketResult CreatePacketResult(const PacketInFlightInfo& info,
                                bool previously_reported_lost,
                                std::optional<PacketDeliveryInfo> delivery_info,
                                Timestamp feedback_time,
                                TimeDelta one_way_delay) {
  PacketResult packet_result;
  packet_result.sent_packet.send_time = info.send_time();
  packet_result.sent_packet.sequence_number = info.packet_id;
  packet_result.sent_packet.size = info.packet_size();
  packet_result.sent_with_ect1 = info.ecn != EcnMarking::kNotEct;

  if (delivery_info.has_value()) {
    packet_result.receive_time =
        Timestamp::Micros(delivery_info->receive_time_us);
    packet_result.arrival_time_offset =
        feedback_time - packet_result.receive_time - one_way_delay;
    packet_result.ecn = delivery_info->ecn;
    if (previously_reported_lost) {
      packet_result.reported_recovered_for_the_first_time = true;
    }
  } else {
    packet_result.reported_lost_for_the_first_time = true;
  }
  return packet_result;
}

}  // namespace

// static
int CcFeedbackGenerator::CountCeMarks(
    const TransportPacketsFeedback& feedback) {
  int number_of_ce_marks = 0;
  for (const PacketResult& packet : feedback.packet_feedbacks) {
    if (packet.ecn == EcnMarking::kCe) {
      ++number_of_ce_marks;
    }
  }
  return number_of_ce_marks;
}

CcFeedbackGenerator::CcFeedbackGenerator(Config config)
    : packet_size_(config.packet_size),
      time_between_feedback_(config.time_between_feedback),
      one_way_delay_(TimeDelta::Millis(config.network_config.queue_delay_ms)),
      send_as_ect1_(config.send_as_ect1),
      network_(config.network_config,
               /*random_seed=*/1,
               std::move(config.queue)) {}

TransportPacketsFeedback CcFeedbackGenerator::ProcessUntilNextFeedback(
    DataRate send_rate,
    SimulatedClock& clock,
    absl::AnyInvocable<void(const SentPacket&)> sent_packet_cb,
    TimeDelta max_time) {
  Timestamp end_time = clock.CurrentTime() + max_time;
  while (clock.CurrentTime() < end_time) {
    std::optional<SentPacket> sent_packet =
        MaybeSendPackets(clock.CurrentTime(), send_rate);
    ProcessNetwork(clock.CurrentTime());
    if (sent_packet_cb && sent_packet.has_value()) {
      sent_packet_cb(*sent_packet);
    }
    std::optional<TransportPacketsFeedback> feedback =
        MaybeSendFeedback(clock.CurrentTime());
    if (feedback.has_value()) {
      return *feedback;
    }
    if (!sent_packet.has_value() && !feedback.has_value()) {
      clock.AdvanceTime(TimeDelta::Millis(1));
    }
  }
  ADD_FAILURE() << "No feedback received after " << max_time;
  return TransportPacketsFeedback();
}

std::optional<SentPacket> CcFeedbackGenerator::MaybeSendPackets(
    Timestamp time,
    DataRate send_rate) {
  if (last_send_budget_update.IsInfinite()) {
    send_budget_ = packet_size_;
  } else {
    send_budget_ += send_rate * (time - last_send_budget_update);
  }
  last_send_budget_update = time;

  // This simulator pace out packets with perfect pacing.
  if (send_budget_ < packet_size_) {
    return std::nullopt;
  }
    send_budget_ -= packet_size_;
    PacketInFlightInfo packet_info(
        packet_size_, time,
        /*packet_id=*/next_packet_id_++,
        send_as_ect1_ ? EcnMarking::kEct1 : EcnMarking::kNotEct);
    sent_packets_.emplace(packet_info.packet_id,
                          TrackedPacket{.info = packet_info});
    bool packet_sent = network_.EnqueuePacket(packet_info);
    if (!packet_sent) {
      RTC_LOG(LS_VERBOSE) << "Packet " << (next_packet_id_ - 1)
                          << " dropped by queueu ";
    }

    DataSize bytes_in_flight = DataSize::Zero();
    for (const auto& [id, tracked] : sent_packets_) {
      if (!last_acked_sequence_number_.has_value() ||
          id > *last_acked_sequence_number_) {
        bytes_in_flight += tracked.info.packet_size();
      }
    }
    SentPacket sent_packet;
    sent_packet.send_time = packet_info.send_time();
    sent_packet.size = packet_info.packet_size();
    sent_packet.data_in_flight = bytes_in_flight;
    return sent_packet;
}

void CcFeedbackGenerator::ProcessNetwork(Timestamp time) {
  std::vector<PacketDeliveryInfo> received_packets =
      network_.DequeueDeliverablePackets(time.us());
  for (const PacketDeliveryInfo& packet : received_packets) {
    if (packet.receive_time_us != PacketDeliveryInfo::kNotReceived) {
      packets_received_.push_back(packet);
    }
  }
}

std::optional<TransportPacketsFeedback>
CcFeedbackGenerator::MaybeSendFeedback(Timestamp time) {
  if (packets_received_.empty()) {
    return std::nullopt;
  }
  if (last_feedback_time_.IsInfinite()) {
    last_feedback_time_ =
        Timestamp::Micros(packets_received_.front().receive_time_us) +
        one_way_delay_;
  }
  if (time - last_feedback_time_ < time_between_feedback_) {
    return std::nullopt;
  }
  // Time to deliver feedback if there are packets to deliver.
  TransportPacketsFeedback feedback;
  // Deliver feedback one way delay later than when the packets were
  // received.
  while (!packets_received_.empty() &&
         time - Timestamp::Micros(packets_received_.front().receive_time_us) >=
             one_way_delay_) {
    PacketDeliveryInfo delivery_info = packets_received_.front();
    packets_received_.pop_front();

    if (!last_acked_sequence_number_.has_value() ||
        static_cast<int64_t>(delivery_info.packet_id) >
            *last_acked_sequence_number_) {
      last_acked_sequence_number_ = delivery_info.packet_id;
    }

    auto it = sent_packets_.find(delivery_info.packet_id);
    if (it != sent_packets_.end()) {
      PacketResult packet_result = CreatePacketResult(
          it->second.info, it->second.previously_reported_lost, delivery_info,
          time, one_way_delay_);
      feedback.packet_feedbacks.push_back(packet_result);
      sent_packets_.erase(it);
    }
  }

  if (last_acked_sequence_number_.has_value()) {
    for (auto it = sent_packets_.begin();
         it != sent_packets_.end() && it->first < *last_acked_sequence_number_;
         ++it) {
      if (!it->second.previously_reported_lost) {
        it->second.previously_reported_lost = true;
        PacketResult packet_result = CreatePacketResult(
            it->second.info, it->second.previously_reported_lost, std::nullopt,
            time, one_way_delay_);
        feedback.packet_feedbacks.push_back(packet_result);
      }
    }
  }

  if (feedback.packet_feedbacks.empty()) {
    return std::nullopt;
  }

  for (auto it = sent_packets_.begin(); it != sent_packets_.end();) {
    if (time - it->second.info.send_time() > TimeDelta::Seconds(2)) {
      it = sent_packets_.erase(it);
    } else {
      ++it;
    }
  }

  std::sort(feedback.packet_feedbacks.begin(), feedback.packet_feedbacks.end(),
            [](const PacketResult& lhs, const PacketResult& rhs) {
              return lhs.sent_packet.sequence_number <
                     rhs.sent_packet.sequence_number;
            });

  for (const auto& [id, tracked] : sent_packets_) {
    if (!last_acked_sequence_number_.has_value() ||
        id > *last_acked_sequence_number_) {
      feedback.data_in_flight += tracked.info.packet_size();
    }
  }
  feedback.feedback_time = time;
  last_feedback_time_ = time;
  return feedback;
}
}  // namespace webrtc
