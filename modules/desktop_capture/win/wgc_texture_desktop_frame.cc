/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/desktop_capture/win/wgc_texture_desktop_frame.h"

#include <comdef.h>
#include <d3d11_4.h>
#include <dxgi1_2.h>

#include <utility>

#include "api/sequence_checker.h"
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
      return {};                                                         \
    }                                                                    \
  } while (0)

class WgcFrameTexture : public FrameTexture {
 public:
  explicit WgcFrameTexture(Handle handle,
                           DesktopSize size,
                           ComPtr<ID3D11Device> d3d11_device,
                           WgcVideoProcessor* video_processor)
      : FrameTexture(handle),
        size_(size),
        d3d11_device_(d3d11_device),
        video_processor_(video_processor) {}

  ~WgcFrameTexture() override {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    if (handle_ != kInvalidHandle) {
      CloseHandle(handle_);
    }
  }

  std::unique_ptr<DesktopFrame> CreateDesktopFrameFromTexture() override {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    // Open shared resource from handle on source texture D3D11 device.
    ComPtr<ID3D11Texture2D> texture = GetTextureFromHandle(handle_);
    if (!texture) {
      return nullptr;
    }
    ComPtr<ID3D11DeviceContext> device_context;
    d3d11_device_->GetImmediateContext(&device_context);
    if (!mapped_texture_) {
      HRESULT hr = CreateMappedTexture(texture);
      if (FAILED(hr)) {
        return nullptr;
      }
    }
    device_context->CopySubresourceRegion(mapped_texture_.Get(), 0, 0, 0, 0,
                                          texture.Get(), 0, nullptr);
    // Map texture data.
    D3D11_MAPPED_SUBRESOURCE map_info;
    HRESULT hr = device_context->Map(mapped_texture_.Get(), 0, D3D11_MAP_READ,
                                     0, &map_info);
    RETURN_ON_HR_FAILURE(hr, "Failed to map texture");

    std::unique_ptr<DesktopFrame> buffer =
        std::make_unique<BasicDesktopFrame>(size_);
    uint8_t* src_data = static_cast<uint8_t*>(map_info.pData);
    uint8_t* dst_data = buffer->data();
    const int width_in_bytes =
        buffer->size().width() * DesktopFrame::kBytesPerPixel;
    RTC_DCHECK_GE(buffer->stride(), width_in_bytes);
    RTC_DCHECK_GE(map_info.RowPitch, width_in_bytes);
    for (int i = 0; i < size_.height(); i++) {
      memcpy(dst_data, src_data, width_in_bytes);
      dst_data += buffer->stride();
      src_data += map_info.RowPitch;
    }
    device_context->Unmap(mapped_texture_.Get(), 0);
    return buffer;
  }

  bool CopyToNewTexture(Handle new_texture_handle) override {
    RTC_DCHECK_RUN_ON(&sequence_checker_);
    ComPtr<ID3D11Texture2D> texture = GetTextureFromHandle(handle_);
    if (!texture) {
      RTC_LOG(LS_ERROR) << "Failed to get texture from handle.";
      return false;
    }
    ComPtr<ID3D11Texture2D> dst_texture =
        GetTextureFromHandle(new_texture_handle);
    if (!dst_texture) {
      RTC_LOG(LS_ERROR) << "Failed to get texture from new handle.";
      return false;
    }
    D3D11_TEXTURE2D_DESC dst_desc;
    dst_texture->GetDesc(&dst_desc);
    if (static_cast<int32_t>(dst_desc.Width) != size_.width() ||
        static_cast<int32_t>(dst_desc.Height) != size_.height()) {
      RTC_LOG(LS_ERROR) << StringFormat(
          "Destination texture size %dx%d is not equal to source %dx%d.",
          dst_desc.Width, dst_desc.Height, size_.width(), size_.height());
      return false;
    }
    if (dst_desc.Format != DXGI_FORMAT_NV12) {
      RTC_LOG(LS_ERROR) << "Destination texture format is not NV12.";
    }
    // Need VideoProcessorBlt.
    if (!video_processor_->ConvertBGRATextureToNV12(texture.Get(),
                                                    dst_texture.Get())) {
      RTC_LOG(LS_ERROR) << "Failed to convert texture to NV12.";
      return false;
    }
    return true;
  }

 private:
  HRESULT CreateMappedTexture(ComPtr<ID3D11Texture2D> src_texture) {
    RTC_DCHECK_RUN_ON(&sequence_checker_);

    D3D11_TEXTURE2D_DESC src_desc;
    src_texture->GetDesc(&src_desc);
    D3D11_TEXTURE2D_DESC map_desc = {
        .Width = src_desc.Width,
        .Height = src_desc.Height,
        .MipLevels = src_desc.MipLevels,
        .ArraySize = src_desc.ArraySize,
        .Format = src_desc.Format,
        .SampleDesc = src_desc.SampleDesc,
        .Usage = D3D11_USAGE_STAGING,
        .CPUAccessFlags = D3D11_CPU_ACCESS_READ,
    };
    return d3d11_device_->CreateTexture2D(&map_desc, nullptr, &mapped_texture_);
  }

  ComPtr<ID3D11Texture2D> GetTextureFromHandle(HANDLE handle) {
    ComPtr<ID3D11Device1> device1;
    HRESULT hr = d3d11_device_.As(&device1);
    RETURN_ON_HR_FAILURE(hr, "Failed to get ID3D11Device1");

    // Open shared resource from handle on source texture D3D11 device.
    ComPtr<ID3D11Texture2D> texture;
    hr = device1->OpenSharedResource1(handle, IID_PPV_ARGS(&texture));
    RETURN_ON_HR_FAILURE(hr, "Failed to open texture handle");

    return texture;
  }

  DesktopSize size_;
  ComPtr<ID3D11Device> d3d11_device_;
  WgcVideoProcessor* video_processor_;
  ComPtr<ID3D11Texture2D> mapped_texture_;
  SequenceChecker sequence_checker_;
};

}  // namespace

bool WgcVideoProcessor::PrepareVideoProcessor() {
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

bool WgcVideoProcessor::ConvertBGRATextureToNV12(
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

WgcTextureDesktopFrame::WgcTextureDesktopFrame(
    DesktopSize size,
    int stride,
    uint8_t* data,
    std::unique_ptr<FrameTexture> frame_texture)
    : DesktopFrame(size, stride, data, nullptr),
      owned_frame_texture_(std::move(frame_texture)) {
  texture_ = owned_frame_texture_.get();
}

// static
std::unique_ptr<WgcTextureDesktopFrame> WgcTextureDesktopFrame::Create(
    DesktopSize size,
    ComPtr<ID3D11Texture2D> texture,
    WgcVideoProcessor* video_processor) {
  ComPtr<ID3D11Device> texture_device;
  texture->GetDevice(&texture_device);

  ComPtr<IDXGIResource1> dxgi_resource;
  HRESULT hr = texture.As(&dxgi_resource);
  RETURN_ON_HR_FAILURE(hr, "Failed to get DXGI resource");

  HANDLE texture_handle;
  hr = dxgi_resource->CreateSharedHandle(
      nullptr, DXGI_SHARED_RESOURCE_READ | DXGI_SHARED_RESOURCE_WRITE, nullptr,
      &texture_handle);
  RETURN_ON_HR_FAILURE(hr, "Failed to create shared handle");

  std::unique_ptr<WgcFrameTexture> frame_texture =
      std::make_unique<WgcFrameTexture>(texture_handle, size, texture_device,
                                        video_processor);
  return std::unique_ptr<WgcTextureDesktopFrame>(new WgcTextureDesktopFrame(
      size, size.width() * kBytesPerPixel, nullptr, std::move(frame_texture)));
}

}  // namespace webrtc
