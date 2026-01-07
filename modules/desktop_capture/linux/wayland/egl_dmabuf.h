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
#include <gbm.h>

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "modules/desktop_capture/desktop_geometry.h"

namespace webrtc {

class EglDmaBuf {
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

  EglDmaBuf();
  ~EglDmaBuf();

  // Returns whether the image was successfully imported from
  // given DmaBuf and its parameters
  bool ImageFromDmaBuf(const DesktopSize& size,
                       uint32_t format,
                       const std::vector<PlaneData>& plane_datas,
                       uint64_t modifiers,
                       const DesktopVector& offset,
                       const DesktopSize& buffer_size,
                       uint8_t* data);
  std::vector<uint64_t> QueryDmaBufModifiers(uint32_t format);

  bool IsEglInitialized() const { return egl_initialized_; }

 private:
  bool GetClientExtensions(EGLDisplay dpy, EGLint name);

  bool egl_initialized_ = false;
  bool has_image_dma_buf_import_ext_ = false;
  int32_t drm_fd_ = -1;               // for GBM buffer mmap
  gbm_device* gbm_device_ = nullptr;  // for passed GBM buffer retrieval

  GLuint fbo_ = 0;
  GLuint texture_ = 0;
  EGLStruct egl_;

<<<<<<< HEAD   (d1767395b66860a15d55b98849603d396eac090b Stop reading arm_use_neon, arm_version in webrtc)
class EglDmaBuf {
 public:
  EglDmaBuf();
  ~EglDmaBuf() = default;

  // Returns the DRM device to use for querying DMA-BUF modifiers and importing
  // frames. Device selection follows this priority order:
  //
  // 1. Platform device - created from Wayland platform EGL display during
  //    initialization if EGL platform extensions are available
  // 2. First enumerated device - fallback if platform device creation fails,
  //    uses EGL device enumeration to discover available DRM devices
  // 3. nullptr - if no devices are available
  EglDrmDevice* GetRenderDevice();
  // Returns the DRM device given the id or nullptr in case the device is not
  // found
  EglDrmDevice* GetRenderDevice(dev_t id);
  std::vector<dev_t> GetDevices() const;

  bool SetPreferredRenderDevice(dev_t device_id);

 private:
  bool CreatePlatformDevice();
  void EnumerateDrmDevices();

  std::map<dev_t, std::unique_ptr<EglDrmDevice>> devices_;
  std::unique_ptr<EglDrmDevice> default_platform_device_;
  dev_t preferred_render_device_id_ = DEVICE_ID_INVALID;
||||||| BASE   (ea5c2992014f2eb45a299784edb57dc40d2aea29 Revert "Wayland screencast: add support for preferred device)
class EglDmaBuf {
 public:
  EglDmaBuf();
  ~EglDmaBuf() = default;

  // Returns the DRM device to use for querying DMA-BUF modifiers and importing
  // frames. Device selection follows this priority order:
  //
  // 1. Platform device - created from Wayland platform EGL display during
  //    initialization if EGL platform extensions are available
  // 2. First enumerated device - fallback if platform device creation fails,
  //    uses EGL device enumeration to discover available DRM devices
  // 3. nullptr - if no devices are available
  EglDrmDevice* GetRenderDevice();

 private:
  bool CreatePlatformDevice();
  void EnumerateDrmDevices();

  std::map<dev_t, std::unique_ptr<EglDrmDevice>> devices_;
  std::unique_ptr<EglDrmDevice> default_platform_device_;
=======
  std::optional<std::string> GetRenderNode();
>>>>>>> CHANGE (3406f863a5ba48c13fbeda37fa8f0a548e9fddef Revert "Wayland screencast: refactor EGL DMA-BUF handling fo)
};

}  // namespace webrtc

#endif  // MODULES_DESKTOP_CAPTURE_LINUX_WAYLAND_EGL_DMABUF_H_
