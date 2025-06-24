/*
 * Copyright 2025 The WebRTC project authors. All rights reserved.
 *
 * Use of this source code is governed by a BSD-style license
 * that can be found in the LICENSE file in the root of the source
 * tree. An additional intellectual property rights grant can be found
 * in the file PATENTS.  All contributing project authors may
 * be found in the AUTHORS file in the root of the source tree.
 */

#include "video/corruption_detection/video_frame_sampler.h"

#include <cstdint>
#include <memory>
#include <utility>

#include "api/scoped_refptr.h"
#include "api/video/video_frame.h"
#include "api/video/video_frame_buffer.h"
#include "rtc_base/checks.h"

namespace webrtc {

class I420FrameSampler : public VideoFrameSampler {
 public:
  explicit I420FrameSampler(const I420BufferInterface& buffer)
      : buffer_(buffer) {}

  uint8_t GetSampleValue(ChannelType channel, int col, int row) const override {
    RTC_DCHECK_GE(col, 0);
    RTC_DCHECK_GE(row, 0);
    switch (channel) {
      case ChannelType::Y:
        RTC_DCHECK_LT(col, buffer_.width());
        RTC_DCHECK_LT(row, buffer_.height());
        return buffer_.DataY()[row * buffer_.StrideY() + col];
      case ChannelType::U:
        RTC_DCHECK_LT(col, buffer_.ChromaWidth());
        RTC_DCHECK_LT(row, buffer_.ChromaHeight());
        return buffer_.DataU()[row * buffer_.StrideU() + col];
      case ChannelType::V:
        RTC_DCHECK_LT(col, buffer_.ChromaWidth());
        RTC_DCHECK_LT(row, buffer_.ChromaHeight());
        return buffer_.DataV()[row * buffer_.StrideV() + col];
    }
  }

  int width(ChannelType channel) const override {
    switch (channel) {
      case ChannelType::Y:
        return buffer_.width();
      case ChannelType::U:
      case ChannelType::V:
        return buffer_.ChromaWidth();
    }
  }

  int height(ChannelType channel) const override {
    switch (channel) {
      case ChannelType::Y:
        return buffer_.height();
      case ChannelType::U:
      case ChannelType::V:
        return buffer_.ChromaHeight();
    }
  }

 private:
  const I420BufferInterface& buffer_;
};

class OwnedI420FrameSampler : public I420FrameSampler {
 public:
  explicit OwnedI420FrameSampler(
      scoped_refptr<I420BufferInterface> owned_buffer)
      : I420FrameSampler(*owned_buffer),
        owned_buffer_(std::move(owned_buffer)) {}

 private:
  const scoped_refptr<I420BufferInterface> owned_buffer_;
};

class NV12FrameSampler : public VideoFrameSampler {
 public:
  explicit NV12FrameSampler(const NV12BufferInterface& buffer)
      : buffer_(buffer) {}

  uint8_t GetSampleValue(ChannelType channel, int col, int row) const override {
    RTC_DCHECK_GE(col, 0);
    RTC_DCHECK_GE(row, 0);
    switch (channel) {
      case ChannelType::Y:
        RTC_DCHECK_LT(col, buffer_.width());
        RTC_DCHECK_LT(row, buffer_.height());
        return buffer_.DataY()[row * buffer_.StrideY() + col];
      case ChannelType::U:
        RTC_DCHECK_LT(col, buffer_.ChromaWidth());
        RTC_DCHECK_LT(row, buffer_.ChromaHeight());
        return buffer_.DataUV()[row * buffer_.StrideUV() + (col * 2)];
      case ChannelType::V:
        RTC_DCHECK_LT(col, buffer_.ChromaWidth());
        RTC_DCHECK_LT(row, buffer_.ChromaHeight());
        return buffer_.DataUV()[row * buffer_.StrideUV() + (col * 2) + 1];
    }
  }

  int width(ChannelType channel) const override {
    switch (channel) {
      case ChannelType::Y:
        return buffer_.width();
      case ChannelType::U:
      case ChannelType::V:
        return buffer_.ChromaWidth();
    }
  }

  int height(ChannelType channel) const override {
    switch (channel) {
      case ChannelType::Y:
        return buffer_.height();
      case ChannelType::U:
      case ChannelType::V:
        return buffer_.ChromaHeight();
    }
  }

 private:
  const NV12BufferInterface& buffer_;
};

// static
std::unique_ptr<VideoFrameSampler> VideoFrameSampler::Create(
    const VideoFrame& frame) {
  if (frame.video_frame_buffer() == nullptr) {
    return nullptr;
  }
  switch (frame.video_frame_buffer()->type()) {
    case VideoFrameBuffer::Type::kNV12:
      return std::make_unique<NV12FrameSampler>(
          *frame.video_frame_buffer()->GetNV12());
    case VideoFrameBuffer::Type::kI420:
    case VideoFrameBuffer::Type::kI420A:
      return std::make_unique<I420FrameSampler>(
          *frame.video_frame_buffer()->GetI420());
    default:
      return std::make_unique<OwnedI420FrameSampler>(
          frame.video_frame_buffer()->ToI420());
  }
}

}  // namespace webrtc
