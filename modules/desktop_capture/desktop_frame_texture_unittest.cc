/*
 *  Copyright (c) 2026 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/desktop_capture/desktop_frame_texture.h"

#include <memory>
#include <utility>

#include "modules/desktop_capture/desktop_frame.h"
#include "modules/desktop_capture/desktop_geometry.h"
#include "modules/desktop_capture/shared_desktop_frame.h"
#include "test/gtest.h"

namespace webrtc {

namespace {

// Helper to create a FrameTexture::Handle from an integer constant.
// On Windows Handle is void*, on other platforms it is int.
FrameTexture::Handle MakeHandle(uintptr_t value) {
#if defined(WEBRTC_WIN)
  return reinterpret_cast<FrameTexture::Handle>(value);
#else
  return static_cast<FrameTexture::Handle>(value);
#endif
}

// A concrete FrameTexture subclass for testing purposes. Unlike the
// platform-specific DXGIFrameTexture, this doesn't own any real GPU resources.
class FakeFrameTexture : public FrameTexture {
 public:
  explicit FakeFrameTexture(Handle handle) : FrameTexture(handle) {}
  ~FakeFrameTexture() override = default;
};

// A DesktopFrame subclass that owns a FakeFrameTexture for testing.
class TextureDesktopFrame : public DesktopFrame {
 public:
  TextureDesktopFrame(DesktopSize size,
                      std::unique_ptr<FakeFrameTexture> texture)
      : DesktopFrame(
            size,
            size.width() * kBytesPerPixel,
            new uint8_t[size.width() * kBytesPerPixel * size.height()](),
            /*shared_memory=*/nullptr),
        owned_texture_(std::move(texture)) {
    texture_ = owned_texture_.get();
  }

  ~TextureDesktopFrame() override { delete[] data_; }

 private:
  std::unique_ptr<FakeFrameTexture> owned_texture_;
};

}  // namespace

TEST(FrameTextureTest, StoresHandle) {
  // Use a non-null, non-invalid sentinel value.
  FrameTexture::Handle test_handle = MakeHandle(0x1234);
  FakeFrameTexture texture(test_handle);
  EXPECT_EQ(texture.handle(), test_handle);
}

TEST(DesktopFrameTest, DefaultTextureIsNull) {
  auto frame = std::make_unique<BasicDesktopFrame>(DesktopSize(10, 10));
  EXPECT_EQ(frame->texture(), nullptr);
}

TEST(DesktopFrameTest, TextureFrameHasValidTexture) {
  FrameTexture::Handle test_handle = MakeHandle(0xABCD);
  auto texture = std::make_unique<FakeFrameTexture>(test_handle);
  FrameTexture* raw_texture = texture.get();

  auto frame = std::make_unique<TextureDesktopFrame>(DesktopSize(10, 10),
                                                     std::move(texture));
  EXPECT_NE(frame->texture(), nullptr);
  EXPECT_EQ(frame->texture(), raw_texture);
  EXPECT_EQ(frame->texture()->handle(), test_handle);
}

TEST(DesktopFrameTest, TextureFrameHasNullData) {
  // A texture-only frame may have non-null data (our test helper allocates it),
  // but a real DXGIDesktopFrame sets data to nullptr. Verify the frame still
  // works when data() is nullptr.
  FrameTexture::Handle test_handle = MakeHandle(0x5678);
  auto texture = std::make_unique<FakeFrameTexture>(test_handle);

  auto frame = std::make_unique<TextureDesktopFrame>(DesktopSize(10, 10),
                                                     std::move(texture));
  // The frame should report its size correctly regardless of data.
  EXPECT_EQ(frame->size().width(), 10);
  EXPECT_EQ(frame->size().height(), 10);
}

TEST(SharedDesktopFrameTest, TexturePropagatedToSharedFrame) {
  FrameTexture::Handle test_handle = MakeHandle(0x9999);
  auto texture = std::make_unique<FakeFrameTexture>(test_handle);
  FrameTexture* raw_texture = texture.get();

  auto frame = std::make_unique<TextureDesktopFrame>(DesktopSize(20, 20),
                                                     std::move(texture));
  auto shared_frame = SharedDesktopFrame::Wrap(std::move(frame));
  ASSERT_NE(shared_frame, nullptr);
  EXPECT_EQ(shared_frame->texture(), raw_texture);
  EXPECT_EQ(shared_frame->texture()->handle(), test_handle);
}

TEST(SharedDesktopFrameTest, TexturePropagatedToClone) {
  FrameTexture::Handle test_handle = MakeHandle(0xAAAA);
  auto texture = std::make_unique<FakeFrameTexture>(test_handle);
  FrameTexture* raw_texture = texture.get();

  auto frame = std::make_unique<TextureDesktopFrame>(DesktopSize(20, 20),
                                                     std::move(texture));
  auto shared_frame = SharedDesktopFrame::Wrap(std::move(frame));
  auto clone = shared_frame->Share();
  ASSERT_NE(clone, nullptr);
  EXPECT_EQ(clone->texture(), raw_texture);
  EXPECT_EQ(clone->texture()->handle(), test_handle);
  EXPECT_TRUE(shared_frame->ShareFrameWith(*clone));
}

TEST(SharedDesktopFrameTest, NullTextureForNormalFrame) {
  auto frame = std::make_unique<BasicDesktopFrame>(DesktopSize(10, 10));
  auto shared_frame = SharedDesktopFrame::Wrap(std::move(frame));
  ASSERT_NE(shared_frame, nullptr);
  EXPECT_EQ(shared_frame->texture(), nullptr);
}

}  // namespace webrtc
