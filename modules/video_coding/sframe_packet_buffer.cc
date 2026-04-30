/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/video_coding/sframe_packet_buffer.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <vector>

#include "modules/rtp_rtcp/source/sframe_rtp_packet_received.h"
#include "rtc_base/checks.h"
#include "rtc_base/logging.h"
#include "rtc_base/numerics/mod_ops.h"
#include "rtc_base/numerics/sequence_number_util.h"

namespace webrtc {

SFramePacketBuffer::SFramePacketBuffer(size_t start_size, size_t max_size)
    : max_size_(max_size), buffer_(start_size) {}

SFramePacketBuffer::~SFramePacketBuffer() = default;

SFramePacketBuffer::InsertResult SFramePacketBuffer::InsertPacket(
    std::unique_ptr<SframeRtpPacketReceived> packet) {
  uint16_t seq_num = packet->SequenceNumber();
  bool buffer_cleared = false;
  assembled_frame_.reset();

  // Adjust the receive window and reject packets that are too old.
  if (!UpdateWindowStart(seq_num)) {
    return InsertResult::kNoFrame;  // Too old, drop.
  }

  // Find or make room for this packet in the circular buffer.
  auto [outcome, slot] = ResolveSlot(seq_num);
  switch (outcome) {
    case SlotOutcome::kDuplicate:
      return InsertResult::kNoFrame;
    case SlotOutcome::kFull:
      // Buffer full — clear and reclaim the slot.
      RTC_LOG(LS_WARNING) << "SFramePacketBuffer full, clearing.";
      Clear();
      buffer_cleared = true;
      first_seq_num_ = seq_num;
      slot = index(seq_num);
      break;
    case SlotOutcome::kOk:
      break;
  }

  buffer_[slot] = std::move(packet);

  if (buffer_cleared) {
    return InsertResult::kBufferCleared;
  }

  // Check whether this insertion completes a frame.
  if (auto frame = FindFrame(seq_num)) {
    assembled_frame_ = std::move(frame);

    return InsertResult::kAssembled;
  }

  return InsertResult::kNoFrame;
}

SFramePacketBuffer::AssembledFrame SFramePacketBuffer::TakeAssembledFrame() {
  RTC_DCHECK(assembled_frame_.has_value());
  AssembledFrame frame = std::move(*assembled_frame_);
  assembled_frame_.reset();
  return frame;
}

std::pair<SFramePacketBuffer::SlotOutcome, size_t>
SFramePacketBuffer::ResolveSlot(uint16_t seq_num) {
  size_t idx = index(seq_num);

  if (!buffer_[idx]) {
    return {SlotOutcome::kOk, idx};  // Empty slot.
  }

  if (buffer_[idx]->SequenceNumber() == seq_num) {
    return {SlotOutcome::kDuplicate, 0};  // Duplicate.
  }

  // Slot collision with a different seq num. Try to expand.
  while (buffer_[index(seq_num)]) {
    if (!ExpandBufferSize()) {
      return {SlotOutcome::kFull, 0};  // Buffer full, caller handles.
    }
  }

  return {SlotOutcome::kOk, index(seq_num)};  // Expansion resolved collision.
}

std::optional<SFramePacketBuffer::AssembledFrame> SFramePacketBuffer::FindFrame(
    uint16_t seq_num) {
  // Walk backward to find the S=1 (start-of-frame) packet.
  std::optional<uint16_t> start = FindFrameStart(seq_num);
  if (!start) {
    return std::nullopt;
  }

  // Walk forward to find the E=1 (end-of-frame) packet.
  std::optional<uint16_t> end = FindFrameEnd(seq_num, *start);
  if (!end) {
    return std::nullopt;
  }

  // Validate consistency and extract the complete frame.
  return AssembleFrame(*start, *end);
}

std::optional<uint16_t> SFramePacketBuffer::FindFrameStart(uint16_t seq_num) {
  // Walk backward one packet at a time from the insertion point.
  uint16_t start = seq_num;
  for (size_t steps = 0; steps < buffer_.size(); ++steps) {
    size_t idx = index(start);

    // Slot is empty — packet hasn't arrived yet.
    if (!buffer_[idx]) {
      return std::nullopt;
    }

    // Slot holds a packet from a different sequence number (modulo aliasing).
    if (buffer_[idx]->SequenceNumber() != start) {
      return std::nullopt;
    }

    // Reached the first packet of the frame (S-bit set).
    if (buffer_[idx]->descriptor().start) {
      return start;
    }

    // Reached the oldest packet in our window without finding S-bit.
    if (start == *first_seq_num_) {
      return std::nullopt;
    }

    --start;  // Continue walking backward.
  }

  return std::nullopt;
}

std::optional<uint16_t> SFramePacketBuffer::FindFrameEnd(uint16_t seq_num,
                                                         uint16_t start) {
  // Walk forward one packet at a time from the insertion point.
  uint16_t end = seq_num;
  while (true) {
    size_t idx = index(end);

    // Slot is empty — packet hasn't arrived yet.
    if (!buffer_[idx]) {
      return std::nullopt;
    }

    // Slot holds a packet from a different sequence number (modulo aliasing).
    if (buffer_[idx]->SequenceNumber() != end) {
      return std::nullopt;
    }

    // Reached the last packet of the frame (E-bit set).
    if (buffer_[idx]->descriptor().end) {
      return end;
    }

    ++end;  // Continue walking forward (wraps around uint16_t).

    // Prevent scanning beyond the buffer capacity.
    if (ForwardDiff<uint16_t>(start, end) >= buffer_.size()) {
      return std::nullopt;
    }
  }
}

std::optional<SFramePacketBuffer::AssembledFrame>
SFramePacketBuffer::AssembleFrame(uint16_t start, uint16_t end) {
  // Number of packets in the [start, end] range, wraps correctly.
  const size_t frame_size = ForwardDiff<uint16_t>(start, end) + 1;

  // Use the first packet as reference for consistency checks.
  const auto& first_pkt = *buffer_[index(start)];
  const bool t_bit = first_pkt.descriptor().packetized;
  const uint8_t pt = first_pkt.PayloadType();
  const uint32_t ts = first_pkt.Timestamp();

  // Helper to clear all packets in the frame range on validation failure.
  auto drop_frame = [&](const char* reason, uint16_t bad_seq) {
    RTC_LOG(LS_WARNING) << "SFramePacketBuffer: " << reason
                        << ", seq=" << bad_seq << ". Dropping frame [" << start
                        << ".." << end << "].";
    uint16_t s = start;
    for (size_t i = 0; i < frame_size; ++i, ++s) {
      buffer_[index(s)].reset();
    }
  };

  // Verify that all packets in the frame share the same T-bit, PT, and
  // timestamp. A mismatch means corrupted or spurious packets slipped in.
  uint16_t s = start;
  for (size_t i = 0; i < frame_size; ++i, ++s) {
    const auto& pkt = *buffer_[index(s)];
    if (pkt.descriptor().packetized != t_bit) {
      drop_frame("T-bit mismatch", pkt.SequenceNumber());
      return std::nullopt;
    }

    if (pkt.PayloadType() != pt) {
      drop_frame("payload type mismatch", pkt.SequenceNumber());
      return std::nullopt;
    }

    if (pkt.Timestamp() != ts) {
      drop_frame("timestamp mismatch", pkt.SequenceNumber());
      return std::nullopt;
    }
  }

  // Validation passed — move packets out of the buffer into the result.
  AssembledFrame result;
  result.packetized = t_bit;
  result.packets.reserve(frame_size);

  s = start;
  for (size_t i = 0; i < frame_size; ++i, ++s) {
    size_t idx = index(s);
    result.packets.push_back(buffer_[idx]->TakePacket());
    buffer_[idx].reset();
  }

  return result;
}

void SFramePacketBuffer::ClearTo(uint16_t seq_num) {
  // Nothing to clear if the buffer hasn't been used yet.
  if (!first_seq_num_) {
    return;
  }

  // Ignore if the window already starts past the requested point.
  if (AheadOf<uint16_t>(*first_seq_num_, seq_num)) {
    return;
  }

  // ClearTo is inclusive, so advance one past the target.
  uint16_t target = seq_num + 1;

  // Walk from the current window start to the target, clearing slots whose
  // packets fall within the cleared range.  Only reset slots that actually
  // belong to the old range (a slot may hold a newer packet due to modulo
  // aliasing).
  size_t diff = ForwardDiff<uint16_t>(*first_seq_num_, target);
  size_t iterations = std::min(diff, buffer_.size());
  uint16_t cur = *first_seq_num_;
  for (size_t i = 0; i < iterations; ++i) {
    auto& slot = buffer_[index(cur)];
    if (slot && AheadOf<uint16_t>(target, slot->SequenceNumber())) {
      slot.reset();
    }
    ++cur;
  }

  // Advance the window start and lock it so late packets can't move it back.
  first_seq_num_ = target;
  is_cleared_to_first_seq_num_ = true;
}

void SFramePacketBuffer::Clear() {
  for (auto& slot : buffer_) {
    slot.reset();
  }
  first_seq_num_.reset();
  is_cleared_to_first_seq_num_ = false;
}

bool SFramePacketBuffer::UpdateWindowStart(uint16_t seq_num) {
  // First packet ever — initialize the window.
  if (!first_seq_num_) {
    first_seq_num_ = seq_num;
  } else if (AheadOf(*first_seq_num_, seq_num)) {
    // Packet arrived before our current window start (reordered).

    // ClearTo was called — the window start was explicitly set and we must
    // not move it backward.
    if (is_cleared_to_first_seq_num_) {
      return false;
    }

    // Packet is so old it wouldn't fit in the buffer.
    if (ForwardDiff<uint16_t>(seq_num, *first_seq_num_) >= buffer_.size()) {
      return false;
    }

    // Extend the window backward to include this reordered packet.
    first_seq_num_ = seq_num;
  }
  return true;
}

bool SFramePacketBuffer::ExpandBufferSize() {
  if (buffer_.size() >= max_size_) {
    RTC_LOG(LS_WARNING) << "SFramePacketBuffer already at max size ("
                        << max_size_ << "), cannot expand.";
    return false;
  }

  size_t new_size = std::min(max_size_, 2 * buffer_.size());
  std::vector<std::unique_ptr<SframeRtpPacketReceived>> new_buffer(new_size);
  for (auto& entry : buffer_) {
    if (entry) {
      new_buffer[entry->SequenceNumber() % new_size] = std::move(entry);
    }
  }
  buffer_ = std::move(new_buffer);
  RTC_LOG(LS_INFO) << "SFramePacketBuffer expanded to " << new_size;
  return true;
}

}  // namespace webrtc
