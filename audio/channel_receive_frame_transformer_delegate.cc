/*
 *  Copyright (c) 2020 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "audio/channel_receive_frame_transformer_delegate.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>

#include "api/array_view.h"
#include "api/frame_transformer_interface.h"
#include "api/rtp_headers.h"
#include "api/rtp_packet_info.h"
#include "api/scoped_refptr.h"
#include "api/sequence_checker.h"
#include "api/task_queue/task_queue_base.h"
#include "api/units/time_delta.h"
#include "api/units/timestamp.h"
#include "rtc_base/buffer.h"
#include "rtc_base/checks.h"
#include "system_wrappers/include/ntp_time.h"

namespace webrtc {

class TransformableIncomingAudioFrame
    : public TransformableAudioFrameInterface {
 public:
  TransformableIncomingAudioFrame(ArrayView<const uint8_t> payload,
                                  const RtpPacketInfo& packet_info,
                                  uint32_t ssrc,
                                  const std::string& codec_mime_type)
      : TransformableAudioFrameInterface(Passkey()),
        payload_(payload.data(), payload.size()),
        packet_info_(packet_info),
        ssrc_(ssrc),
        codec_mime_type_(codec_mime_type) {}
  ~TransformableIncomingAudioFrame() override = default;
  ArrayView<const uint8_t> GetData() const override { return payload_; }

  void SetData(ArrayView<const uint8_t> data) override {
    payload_.SetData(data.data(), data.size());
  }

  void SetRTPTimestamp(uint32_t timestamp) override {
    packet_info_.set_rtp_timestamp(timestamp);
  }

  uint8_t GetPayloadType() const override {
    return packet_info_.payload_type();
  }
  uint32_t GetSsrc() const override { return ssrc_; }
  uint32_t GetTimestamp() const override {
    return packet_info_.rtp_timestamp();
  }
  ArrayView<const uint32_t> GetContributingSources() const override {
    return ArrayView<const uint32_t>(packet_info_.csrcs());
  }
  Direction GetDirection() const override { return Direction::kReceiver; }

  std::string GetMimeType() const override { return codec_mime_type_; }
  const std::optional<uint16_t> SequenceNumber() const override {
    return packet_info_.sequence_number();
  }

  std::optional<uint64_t> AbsoluteCaptureTimestamp() const override {
    // This could be extracted from received header extensions + extrapolation,
    // if required in future, eg for being able to re-send received frames.
    return std::nullopt;
  }
  const RtpPacketInfo& PacketInfo() const { return packet_info_; }

  FrameType Type() const override {
    if (!packet_info_.audio_lvl()) {
      // Audio level extension not set.
      return FrameType::kAudioFrameCN;
    }
    return packet_info_.audio_lvl()->voice_activity()
               ? FrameType::kAudioFrameSpeech
               : FrameType::kAudioFrameCN;
  }

  std::optional<uint8_t> AudioLevel() const override {
    if (!packet_info_.audio_lvl()) {
      return std::nullopt;
    }
    return packet_info_.audio_lvl()->level();
  }

  bool CanSetAudioLevel() const override { return true; }

  void SetAudioLevel(std::optional<uint8_t> audio_level_dbov) override {
    packet_info_.set_audio_lvl(
        audio_level_dbov
            ? std::make_optional(webrtc::AudioLevel(
                  /*voice_activity=*/true,
                  std::min(*audio_level_dbov, static_cast<uint8_t>(127u))))
            : std::nullopt);
  }

  std::optional<Timestamp> ReceiveTime() const override {
    return packet_info_.receive_time() == Timestamp::MinusInfinity()
               ? std::nullopt
               : std::optional<Timestamp>(packet_info_.receive_time());
  }

  std::optional<Timestamp> CaptureTime() const override {
    if (packet_info_.absolute_capture_time()) {
      return Timestamp::Micros(UQ32x32ToInt64Us(
          packet_info_.absolute_capture_time()->absolute_capture_timestamp));
    }
    return std::nullopt;
  }

  std::optional<TimeDelta> SenderCaptureTimeOffset() const override {
    if (packet_info_.absolute_capture_time() &&
        packet_info_.absolute_capture_time()->estimated_capture_clock_offset) {
      return TimeDelta::Micros(
          Q32x32ToInt64Us(*packet_info_.absolute_capture_time()
                               ->estimated_capture_clock_offset));
    }
    return std::nullopt;
  }

 private:
  Buffer payload_;
  RtpPacketInfo packet_info_;
  uint32_t ssrc_;
  std::string codec_mime_type_;
};

ChannelReceiveFrameTransformerDelegate::ChannelReceiveFrameTransformerDelegate(
    ReceiveFrameCallback receive_frame_callback,
    scoped_refptr<FrameTransformerInterface> frame_transformer,
    TaskQueueBase* channel_receive_thread)
    : receive_frame_callback_(receive_frame_callback),
      frame_transformer_(std::move(frame_transformer)),
      channel_receive_thread_(channel_receive_thread) {}

void ChannelReceiveFrameTransformerDelegate::Init() {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  frame_transformer_->RegisterTransformedFrameCallback(
      scoped_refptr<TransformedFrameCallback>(this));
}

void ChannelReceiveFrameTransformerDelegate::Reset() {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  frame_transformer_->UnregisterTransformedFrameCallback();
  frame_transformer_ = nullptr;
  receive_frame_callback_ = ReceiveFrameCallback();
}

void ChannelReceiveFrameTransformerDelegate::Transform(
    ArrayView<const uint8_t> packet,
    const RtpPacketInfo& packet_info,
    uint32_t ssrc,
    const std::string& codec_mime_type) {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  if (short_circuit_) {
    receive_frame_callback_(packet, packet_info);
  } else {
    frame_transformer_->Transform(
        std::make_unique<TransformableIncomingAudioFrame>(
            packet, packet_info, ssrc, codec_mime_type));
  }
}

void ChannelReceiveFrameTransformerDelegate::OnTransformedFrame(
    std::unique_ptr<TransformableFrameInterface> frame) {
  scoped_refptr<ChannelReceiveFrameTransformerDelegate> delegate(this);
  channel_receive_thread_->PostTask(
      [delegate = std::move(delegate), frame = std::move(frame)]() mutable {
        delegate->ReceiveFrame(std::move(frame));
      });
}

void ChannelReceiveFrameTransformerDelegate::StartShortCircuiting() {
  scoped_refptr<ChannelReceiveFrameTransformerDelegate> delegate(this);
  channel_receive_thread_->PostTask([delegate = std::move(delegate)]() mutable {
    RTC_DCHECK_RUN_ON(&delegate->sequence_checker_);
    delegate->short_circuit_ = true;
  });
}

void ChannelReceiveFrameTransformerDelegate::ReceiveFrame(
    std::unique_ptr<TransformableFrameInterface> frame) const {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  if (!receive_frame_callback_)
    return;

  auto* transformed_frame =
      static_cast<TransformableAudioFrameInterface*>(frame.get());
  RtpPacketInfo rtp_packet_info;
  rtp_packet_info.set_receive_time(
      transformed_frame->ReceiveTime().value_or(Timestamp::MinusInfinity()));
  if (frame->GetDirection() ==
      TransformableFrameInterface::Direction::kSender) {
    rtp_packet_info.set_payload_type(transformed_frame->GetPayloadType());
    rtp_packet_info.set_rtp_timestamp(transformed_frame->GetTimestamp());
    rtp_packet_info.set_ssrc(transformed_frame->GetSsrc());
    if (transformed_frame->AbsoluteCaptureTimestamp().has_value()) {
      AbsoluteCaptureTime capture_time;
      capture_time.absolute_capture_timestamp =
          transformed_frame->AbsoluteCaptureTimestamp().value();
      rtp_packet_info.set_absolute_capture_time(std::move(capture_time));
    }
    if (transformed_frame->AudioLevel().has_value()) {
      // TODO(crbug.com/webrtc/419746427): Add support for voice activity in
      // TransformableAudioFrameInterface.
      rtp_packet_info.set_audio_lvl(AudioLevel(
          /*voice_activity=*/true, *transformed_frame->AudioLevel()));
    }
  } else {
    auto* transformed_incoming_frame =
        static_cast<TransformableIncomingAudioFrame*>(frame.get());
    rtp_packet_info = transformed_incoming_frame->PacketInfo();
  }

  // TODO(crbug.com/1464860): Take an explicit struct with the required
  // information rather than the RTPHeader to make it easier to
  // construct the required information when injecting transformed frames not
  // originally from this receiver.
  receive_frame_callback_(frame->GetData(), rtp_packet_info);
}

scoped_refptr<FrameTransformerInterface>
ChannelReceiveFrameTransformerDelegate::FrameTransformer() {
  RTC_DCHECK_RUN_ON(&sequence_checker_);
  return frame_transformer_;
}

std::unique_ptr<TransformableAudioFrameInterface> CloneReceiverAudioFrame(
    TransformableAudioFrameInterface* original) {
  RTC_CHECK(original->GetDirection() ==
            TransformableFrameInterface::Direction::kReceiver);

  auto* original_incoming_frame =
      static_cast<TransformableIncomingAudioFrame*>(original);
  return std::make_unique<TransformableIncomingAudioFrame>(
      original->GetData(), original_incoming_frame->PacketInfo(),
      original->GetSsrc(), original->GetMimeType());
}
}  // namespace webrtc
