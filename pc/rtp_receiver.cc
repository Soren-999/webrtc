/*
 *  Copyright 2015 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "pc/rtp_receiver.h"

#include <atomic>
#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "api/media_stream_interface.h"
#include "api/rtc_error.h"
#include "api/scoped_refptr.h"
#include "api/sequence_checker.h"
#include "api/sframe/sframe_decrypter_interface.h"
#include "pc/media_stream.h"
#include "pc/media_stream_proxy.h"
#include "pc/sframe_enablement_delegate.h"
#include "rtc_base/thread.h"

namespace webrtc {

// This function is only expected to be called on the signalling thread.
// On the other hand, some test or even production setups may use
// several signaling threads.
int RtpReceiverInternal::GenerateUniqueId() {
  static std::atomic<int> g_unique_id{0};

  return ++g_unique_id;
}

std::vector<scoped_refptr<MediaStreamInterface>>
RtpReceiverInternal::CreateStreamsFromIds(std::vector<std::string> stream_ids) {
  std::vector<scoped_refptr<MediaStreamInterface>> streams(stream_ids.size());
  for (size_t i = 0; i < stream_ids.size(); ++i) {
    streams[i] = MediaStreamProxy::Create(
        Thread::Current(), MediaStream::Create(std::move(stream_ids[i])));
  }
  return streams;
}

RtpReceiverBase::RtpReceiverBase(
    Thread* worker_thread,
    SframeEnablementDelegate* sframe_enablement_delegate)
    : worker_thread_(worker_thread),
      sframe_enablement_delegate_(sframe_enablement_delegate) {}

RTCErrorOr<scoped_refptr<SframeDecrypterInterface>>
RtpReceiverBase::CreateSframeDecrypterOrError(
    const SframeDecrypterInit& options) {
  RTC_DCHECK_RUN_ON(&signaling_thread_checker_);

  // Notify the transceiver via the delegate that SFrame is being enabled.
  if (sframe_enablement_delegate_) {
    RTCError error = sframe_enablement_delegate_->TryToEnableSframe();
    if (!error.ok()) {
      return std::move(error);
    }
  }

  // TODO(bugs.webrtc.org/479862368): Create the internal Sframe decryption
  // pipeline and return a key management handle.
  return RTCError(RTCErrorType::UNSUPPORTED_OPERATION,
                  "Sframe decrypter not yet implemented");
}

}  // namespace webrtc
