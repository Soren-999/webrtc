/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_DESKTOP_CAPTURE_WIN_D3D11_VIDEO_PROCESSOR_H_
#define MODULES_DESKTOP_CAPTURE_WIN_D3D11_VIDEO_PROCESSOR_H_

#include <d3d11.h>
#include <wrl/client.h>

#include "modules/desktop_capture/desktop_geometry.h"

namespace webrtc {

// Used to convert texture of DXGIDesktopFrame BGRA to NV12 destination.
class D3D11VideoProcessor {
 public:
  D3D11VideoProcessor(DesktopSize size,
                      Microsoft::WRL::ComPtr<ID3D11Device> d3d11_device)
      : size_(size), d3d11_device_(d3d11_device) {}
  virtual ~D3D11VideoProcessor() = default;

  // Prepare video processor for NV12 texture converting.
  bool PrepareVideoProcessor();

  // Convert BGRA texture to shared NV12 texture.
  bool ConvertBGRATextureToNV12(ID3D11Texture2D* input_texture,
                                ID3D11Texture2D* output_texture);

 private:
  DesktopSize size_;
  Microsoft::WRL::ComPtr<ID3D11Device> d3d11_device_;
  Microsoft::WRL::ComPtr<ID3D11VideoDevice> video_device_;
  Microsoft::WRL::ComPtr<ID3D11VideoProcessorEnumerator> processor_enumerator_;
  Microsoft::WRL::ComPtr<ID3D11VideoProcessor> video_processor_;
  Microsoft::WRL::ComPtr<ID3D11VideoContext> video_context_;
};

}  // namespace webrtc

#endif  // MODULES_DESKTOP_CAPTURE_WIN_D3D11_VIDEO_PROCESSOR_H_
