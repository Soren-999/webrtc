/*
 *  Copyright (c) 2017 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "call/rtp_stream_receiver_controller.h"

#include <cstdint>
#include <memory>
#include <utility>

#include "absl/base/nullability.h"
#include "absl/functional/any_invocable.h"
#include "api/scoped_refptr.h"
#include "api/sequence_checker.h"
#include "api/task_queue/pending_task_safety_flag.h"
#include "api/task_queue/task_queue_base.h"
#include "call/rtp_packet_sink_interface.h"
#include "call/rtp_stream_receiver_controller_interface.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"

namespace webrtc {

RtpStreamReceiverController::Receiver::Receiver(
    RtpStreamReceiverController* controller,
    uint32_t ssrc,
    RtpPacketSinkInterface* sink)
    : controller_(controller), sink_(sink) {
  controller_->sink_validator_->OnSinkAdded(sink_);
  auto add_sink =
      [controller = controller_, ssrc, sink = sink_] {
        if (!controller->AddSink(ssrc, sink)) {
          RTC_LOG(LS_ERROR)
              << "RtpStreamReceiverController::Receiver::Receiver: Sink "
                 "could not be added for SSRC="
              << ssrc << ".";
        }
      };
  if (controller_->network_thread_->IsCurrent()) {
    RTC_DCHECK(controller_->network_safety_->alive());
    add_sink();
  } else {
    controller_->network_thread_->PostTask(
        SafeTask(controller_->network_safety_, std::move(add_sink)));
  }
}

RtpStreamReceiverController::Receiver::~Receiver() {
  controller_->sink_validator_->OnSinkRemoved(sink_);
  // In multi-threaded environments, Receiver::Receiver() posts add_sink() via
  // SafeTask. Since network_safety_ is inactive after disconnect, add_sink()
  // gets dropped and recreated sinks never enter the demuxer. In
  // single-threaded tests, Receiver::Receiver() executes add_sink()
  // synchronously, bypassing the safety flag check. That's why we need to be
  // aware of that configuration in the destructor and not check the safety flag
  // in such cases.
  bool single_threaded =
      (controller_->network_thread_ == controller_->worker_thread_);
  auto remove_sink = [controller = controller_, sink = sink_,
                      flag = controller_->network_safety_,
                      on_removed = std::move(on_removed_),
                      single_threaded]() mutable {
    if (flag->alive() || single_threaded) {
      controller->RemoveSink(sink);
    }
    if (on_removed) {
      std::move(on_removed)();
    }
  };
  if (controller_->network_thread_->IsCurrent()) {
    remove_sink();
  } else {
    controller_->network_thread_->PostTask(std::move(remove_sink));
  }
}

void RtpStreamReceiverController::Receiver::SetOnRemoved(
    absl::AnyInvocable<void() &&> on_removed) {
  on_removed_ = std::move(on_removed);
}

RtpStreamReceiverController::RtpStreamReceiverController(
    TaskQueueBase* absl_nonnull network_thread,
    TaskQueueBase* absl_nonnull worker_thread,
    RtpSinkValidator* absl_nonnull sink_validator)
    : network_thread_(network_thread),
      worker_thread_(worker_thread),
      sink_validator_(sink_validator) {
  RTC_DCHECK(network_thread_);
  RTC_DCHECK(worker_thread_);
  RTC_DCHECK(sink_validator_);
  demuxer_sequence_.Detach();
}

RtpStreamReceiverController::~RtpStreamReceiverController() {
  worker_safety_->SetNotAlive();
}

std::unique_ptr<RtpStreamReceiverInterface>
RtpStreamReceiverController::CreateReceiver(uint32_t ssrc,
                                            RtpPacketSinkInterface* sink) {
  return std::make_unique<Receiver>(this, ssrc, sink);
}

void RtpStreamReceiverController::DisconnectFromNetworkThread() {
  RTC_DCHECK_RUN_ON(&demuxer_sequence_);
  demuxer_.RemoveAllSinks();
  network_safety_->SetNotAlive();
}

bool RtpStreamReceiverController::IsEmpty() const {
  RTC_DCHECK_RUN_ON(&demuxer_sequence_);
  return demuxer_.IsEmpty();
}

RtpPacketSinkInterface* RtpStreamReceiverController::ResolveSink(
    const RtpPacketReceived& packet) {
  RTC_DCHECK_RUN_ON(&demuxer_sequence_);
  return demuxer_.ResolveSink(packet);
}

bool RtpStreamReceiverController::OnRtpPacket(const RtpPacketReceived& packet) {
  RTC_DCHECK_RUN_ON(&demuxer_sequence_);
  return demuxer_.OnRtpPacket(packet);
}

void RtpStreamReceiverController::OnRecoveredPacket(
    const RtpPacketReceived& packet) {
  auto demux_and_post = [this, packet]() mutable {
    RTC_DCHECK_RUN_ON(&demuxer_sequence_);
    if (RtpPacketSinkInterface* sink = demuxer_.ResolveSink(packet)) {
      worker_thread_->PostTask(
          SafeTask(worker_safety_, [sink, validator = sink_validator_,
                                    packet = std::move(packet)]() mutable {
            if (validator->IsValidSink(sink)) {
              sink->OnRtpPacket(packet);
            }
          }));
    }
  };

  if (network_thread_->IsCurrent()) {
    demux_and_post();
  } else {
    network_thread_->PostTask(
        SafeTask(network_safety_, std::move(demux_and_post)));
  }
}

bool RtpStreamReceiverController::AddSink(uint32_t ssrc,
                                          RtpPacketSinkInterface* sink) {
  RTC_DCHECK_RUN_ON(&demuxer_sequence_);
  return demuxer_.AddSink(ssrc, sink);
}

bool RtpStreamReceiverController::RemoveSink(
    const RtpPacketSinkInterface* sink) {
  RTC_DCHECK_RUN_ON(&demuxer_sequence_);
  return demuxer_.RemoveSink(sink);
}

}  // namespace webrtc
