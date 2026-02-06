/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/desktop_capture/win/d3d11_video_processor.h"

#include <d3d11_4.h>

#include "modules/desktop_capture/win/desktop_capture_utils.h"
#include "rtc_base/logging.h"
#include "rtc_base/strings/string_format.h"

using Microsoft::WRL::ComPtr;

namespace webrtc {

namespace {

#define RETURN_ON_HR_FAILURE(hr, msg)                                    \
  do {                                                                   \
    if (FAILED(hr)) {                                                    \
      RTC_LOG(LS_ERROR) << msg << ": "                                   \
                        << desktop_capture::utils::ComErrorToString(hr); \
      return false;                                                      \
    }                                                                    \
  } while (0)

}  // namespace

bool D3D11VideoProcessor::PrepareVideoProcessor() {
  HRESULT hr = d3d11_device_.As(&video_device_);
  RETURN_ON_HR_FAILURE(hr, "Failed to get video device");

  ComPtr<ID3D11DeviceContext> device_context;
  d3d11_device_->GetImmediateContext(&device_context);
  hr = device_context.As(&video_context_);
  RETURN_ON_HR_FAILURE(hr, "Failed to get video context");

  D3D11_VIDEO_PROCESSOR_CONTENT_DESC vp_desc = {
      .InputFrameFormat = D3D11_VIDEO_FRAME_FORMAT_PROGRESSIVE,
      .InputFrameRate = {.Numerator = 60, .Denominator = 1},
      .InputWidth = static_cast<UINT>(size_.width()),
      .InputHeight = static_cast<UINT>(size_.height()),
      .OutputFrameRate = {.Numerator = 60, .Denominator = 1},
      .OutputWidth = static_cast<UINT>(size_.width()),
      .OutputHeight = static_cast<UINT>(size_.height()),
      .Usage = D3D11_VIDEO_USAGE_PLAYBACK_NORMAL,
  };

  hr = video_device_->CreateVideoProcessorEnumerator(&vp_desc,
                                                     &processor_enumerator_);
  RETURN_ON_HR_FAILURE(hr, "Failed to CreateVideoProcessorEnumerator");

  hr = video_device_->CreateVideoProcessor(processor_enumerator_.Get(), 0,
                                           &video_processor_);
  RETURN_ON_HR_FAILURE(hr, "Failed to CreateVideoProcessor");

  video_context_->VideoProcessorSetStreamAutoProcessingMode(
      video_processor_.Get(), 0, FALSE);

  return true;
}

bool D3D11VideoProcessor::ConvertBGRATextureToNV12(
    ID3D11Texture2D* input_texture,
    ID3D11Texture2D* output_texture) {
  D3D11_VIDEO_PROCESSOR_INPUT_VIEW_DESC input_view_desc = {
      .ViewDimension = D3D11_VPIV_DIMENSION_TEXTURE2D,
      .Texture2D = {.MipSlice = 0, .ArraySlice = 0},
  };
  ComPtr<ID3D11VideoProcessorInputView> input_view;
  HRESULT hr = video_device_->CreateVideoProcessorInputView(
      input_texture, processor_enumerator_.Get(), &input_view_desc,
      &input_view);
  RETURN_ON_HR_FAILURE(hr, "Failed to create input view");

  D3D11_VIDEO_PROCESSOR_OUTPUT_VIEW_DESC output_view_desc = {
      .ViewDimension = D3D11_VPOV_DIMENSION_TEXTURE2D,
      .Texture2D = {.MipSlice = 0},
  };
  ComPtr<ID3D11VideoProcessorOutputView> output_view;
  hr = video_device_->CreateVideoProcessorOutputView(
      output_texture, processor_enumerator_.Get(), &output_view_desc,
      &output_view);
  RETURN_ON_HR_FAILURE(hr, "Failed to create output view");

  D3D11_TEXTURE2D_DESC src_desc;
  D3D11_TEXTURE2D_DESC dst_desc;
  input_texture->GetDesc(&src_desc);
  output_texture->GetDesc(&dst_desc);
  if (dst_desc.Width != src_desc.Width || dst_desc.Height != src_desc.Height) {
    RTC_LOG(LS_ERROR) << StringFormat(
        "Convert destination texture size %dx%d is not equal to source %dx%d.",
        dst_desc.Width, dst_desc.Height, src_desc.Width, src_desc.Height);
    return false;
  }

  ComPtr<IDXGIKeyedMutex> keyed_mutex;
  hr = output_texture->QueryInterface(IID_PPV_ARGS(&keyed_mutex));
  RETURN_ON_HR_FAILURE(hr, "Failed to get KeyedMutex");

  hr = keyed_mutex->AcquireSync(0, INFINITE);
  RETURN_ON_HR_FAILURE(hr, "Failed to acquire KeyedMutex");

  D3D11_VIDEO_PROCESSOR_STREAM streams = {.Enable = true,
                                          .pInputSurface = input_view.Get()};
  hr = video_context_->VideoProcessorBlt(video_processor_.Get(),
                                         output_view.Get(), 0, 1, &streams);
  RETURN_ON_HR_FAILURE(hr, "Failed to VideoProcessorBlt");

  hr = keyed_mutex->ReleaseSync(0);
  RETURN_ON_HR_FAILURE(hr, "Failed to release KeyedMutex");

  return true;
}

}  // namespace webrtc
