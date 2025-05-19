/*
 *  Copyright (c) 2018 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_AUDIO_PROCESSING_INCLUDE_AUDIO_FRAME_VIEW_H_
#define MODULES_AUDIO_PROCESSING_INCLUDE_AUDIO_FRAME_VIEW_H_

#include <algorithm>
#include <cstddef>

#include "api/audio/audio_view.h"
#include "rtc_base/checks.h"

namespace webrtc {

// Class to pass audio data in T** format, where T is a numeric type.
template <class T>
class AudioFrameView {
 public:
  // `num_channels` and `channel_size` describe the T**
  // `audio_samples`. `audio_samples` is assumed to point to a
  // two-dimensional |num_channels * channel_size| array of floats.
  //
  // Note: The implementation now only requires the first channel pointer.
  // The previous implementation retained a pointer to externally owned array
  // of channel pointers, but since the channel size and count are provided
  // and the array is assumed to be a single two-dimensional array, the other
  // channel pointers can be calculated based on that (which is what the class
  // now uses `DeinterleavedView<>` internally for).
  AudioFrameView(T* const* audio_samples, int num_channels, int channel_size)
      : view_(
            BuildDeInterleavedView(audio_samples, num_channels, channel_size)) {
    RTC_DCHECK_GE(view_.num_channels(), 0);
    RTC_DCHECK_GE(view_.samples_per_channel(), 0);
  }

  // Implicit cast to allow converting AudioFrameView<float> to
  // AudioFrameView<const float>.
  template <class U>
  AudioFrameView(AudioFrameView<U> other) : view_(other.view()) {}

  // Allow constructing AudioFrameView from a DeinterleavedView.
  template <class U>
  explicit AudioFrameView(DeinterleavedView<U> view) : view_(view) {}

  AudioFrameView() = delete;

  int num_channels() const { return view_.num_channels(); }
  int samples_per_channel() const { return view_.samples_per_channel(); }
  MonoView<T> channel(int idx) { return view_[idx]; }
  MonoView<const T> channel(int idx) const { return view_[idx]; }
  MonoView<T> operator[](int idx) { return view_[idx]; }
  MonoView<const T> operator[](int idx) const { return view_[idx]; }

  DeinterleavedView<T> view() { return view_; }
  DeinterleavedView<const T> view() const { return view_; }

 private:
  static DeinterleavedView<T> BuildDeInterleavedView(T* const* audio_samples,
                                                     int num_channels,
                                                     int channel_size) {
    if (num_channels == 0u || channel_size == 0u)
      return DeinterleavedView<T>(static_cast<T*>(nullptr), channel_size,
                                  num_channels);
    if (num_channels == 1)
      return DeinterleavedView<T>(audio_samples[0], channel_size, num_channels);

    size_t padding = 0u;
    // In the (odd) case that we ever get channels handed to us where
    // the first channel pointer is not the first channel
    if (!std::is_sorted(&audio_samples[0], &audio_samples[num_channels])) {
      RTC_DCHECK_NOTREACHED() << "Odd channel order.";
      // Let's default to only use the first channel.
      num_channels = 1;
    } else {
      auto* ch1 = audio_samples[0];
      auto* ch2 = audio_samples[1];
      padding = ch2 - &ch1[channel_size];

      // For the padding detection, we pick a reasonably small number of
      // samples that qualify as padding. If we surpass that size, chances
      // are that we're not looking at co-allocated channel buffers.
      // 16 bytes is used as the byte alignment value in Chromium for
      // AudioBus. For e.g. float buffers, that means alignment at a 4
      // sample boundary and that padding samples would be in the range [1..3].
      constexpr size_t kMaxPaddingSamples = (16 / sizeof(T)) - 1u;
      if (padding > kMaxPaddingSamples) {
        RTC_DCHECK_NOTREACHED() << "Detected padding seems unreasonably large.";
        // Let's default to only use the first channel.
        num_channels = 1;
        padding = 0u;
      } else if (num_channels > 2) {
        // Verify that the same padding applies to all subsequent channels.
        int vetted = 1;
        for (; vetted < num_channels; ++vetted) {
          T* expected_ch = audio_samples[vetted - 1] + channel_size + padding;
          RTC_DCHECK_EQ(expected_ch, audio_samples[vetted]);
          if (expected_ch != audio_samples[vetted]) {
            break;
          }
        }
        num_channels = vetted;
      }
    }

    return DeinterleavedView<T>(audio_samples[0], channel_size, num_channels,
                                padding);
  }

  DeinterleavedView<T> view_;
};
}  // namespace webrtc

#endif  // MODULES_AUDIO_PROCESSING_INCLUDE_AUDIO_FRAME_VIEW_H_
