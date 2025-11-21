/*
 *  Copyright 2021 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#ifndef MODULES_DESKTOP_CAPTURE_LINUX_WAYLAND_EGL_DMABUF_H_
#define MODULES_DESKTOP_CAPTURE_LINUX_WAYLAND_EGL_DMABUF_H_

#include <EGL/egl.h>
#include <EGL/eglplatform.h>
#include <GL/gl.h>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "modules/desktop_capture/desktop_geometry.h"

namespace webrtc {

#define DEVICE_ID_INVALID ((dev_t)0)

class EglDrmDevice {
 public:
  struct EGLStruct {
    std::vector<std::string> extensions;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLContext context = EGL_NO_CONTEXT;
  };

  struct PlaneData {
    int32_t fd;
    uint32_t stride;
    uint32_t offset;
  };

  EglDrmDevice(EGLDisplay display);
  ~EglDrmDevice();

  bool IsInitialized() const { return initialized_; }

  bool ImageFromDmaBuf(const DesktopSize& size,
                       uint32_t format,
                       const std::vector<PlaneData>& plane_datas,
                       uint64_t modifiers,
                       const DesktopVector& offset,
                       const DesktopSize& buffer_size,
                       uint8_t* data);
  std::vector<uint64_t> QueryDmaBufModifiers(uint32_t format);

 private:
  bool EnsureInitialized();

  EGLStruct egl_;
  bool initialized_ = false;
  bool has_image_dma_buf_import_ext_ = false;
  int32_t drm_fd_ = -1;

  GLuint fbo_ = 0;
  GLuint texture_ = 0;
};

class EglDmaBuf {
 public:
  EglDmaBuf(bool create_only_default_device = true);
  ~EglDmaBuf() = default;

  EglDrmDevice* GetRenderDevice();
  const std::map<dev_t, std::unique_ptr<EglDrmDevice>>& GetDevices() const;
  bool SetPreferredRenderDevice(dev_t device_id);

 private:
  bool CreateDefaultPlatformDrmDevice();
  void CreateDrmDevices();

  std::map<dev_t, std::unique_ptr<EglDrmDevice>> devices_;
  std::unique_ptr<EglDrmDevice> default_platform_device_;
  dev_t preferred_render_device_id_ = DEVICE_ID_INVALID;
};

}  // namespace webrtc

#endif  // MODULES_DESKTOP_CAPTURE_LINUX_WAYLAND_EGL_DMABUF_H_
