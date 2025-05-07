/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "modules/desktop_capture/win/full_screen_win_application_handler.h"

#include <string>
#include <vector>

#include "modules/desktop_capture/desktop_capturer.h"
#include "modules/desktop_capture/win/test_support/test_window.h"
#include "modules/desktop_capture/win/window_capture_utils.h"
#include "rtc_base/logging.h"
#include "rtc_base/task_queue_for_test.h"
#include "rtc_base/thread.h"
#include "test/gmock.h"
#include "test/gtest.h"

namespace webrtc {

WindowInfo CreateTestPowerPointWindow(const WCHAR* window_title,
                                      const WCHAR* window_class) {
  return CreateTestWindow(window_title, /*height=*/240, /*width=*/320,
                          /*extended_styles=*/0, window_class);
}

class FullScreenWinApplicationHandlerTest {
 public:
  FullScreenWinApplicationHandlerTest() = default;

  FullScreenWinApplicationHandlerTest(
      const FullScreenWinApplicationHandlerTest&) = delete;
  FullScreenWinApplicationHandlerTest& operator=(
      const FullScreenWinApplicationHandlerTest&) = delete;
};

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasNestedBrackets) {
  WindowInfo info = CreateTestPowerPointWindow(
      L"Test Window Title - PowerPoint", /*window_class=*/L"PPTFrameClass");
  auto fullscreen_ppt_handler = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  CreateTestPowerPointWindow(L"PowerPoint Slide Show - [Test Window Title]",
                             /*window_class=*/L"PPTSlideShowClass");
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0ULL);

  // FindFullScreenWindow should return non-zero value since a fullscreen
  // slideshow presentation is found.
  EXPECT_NE(fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0),
            0);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasExtraSpaces) {
  WindowInfo info = CreateTestPowerPointWindow(
      L" Test  Window  Title  - PowerPoint", /*window_class=*/L"PPTFrameClass");
  auto fullscreen_ppt_handler = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  CreateTestPowerPointWindow(L"PowerPoint Slide Show - [ Test  Window  Title ]",
                             /*window_class=*/L"PPTSlideShowClass");
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0ULL);

  // FindFullScreenWindow should return non-zero value since a fullscreen
  // slideshow presentation is found.
  EXPECT_NE(fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0),
            0);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasNoBrackets) {
  WindowInfo info = CreateTestPowerPointWindow(
      L"Test Window Title - PowerPoint", /*window_class=*/L"PPTFrameClass");
  auto fullscreen_ppt_handler = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  CreateTestPowerPointWindow(L"PowerPoint Slide Show - Test Window Title",
                             /*window_class=*/L"PPTSlideShowClass");
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0ULL);

  // FindFullScreenWindow should return non-zero value since a fullscreen
  // slideshow presentation is found.
  EXPECT_NE(fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0),
            0);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasDashesAndNestedBracket) {
  WindowInfo info = CreateTestPowerPointWindow(
      L"Test -Window - Title - PowerPoint", /*window_class=*/L"PPTFrameClass");
  auto fullscreen_ppt_handler = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  CreateTestPowerPointWindow(L"PowerPoint Slide Show - [Test -Window - Title]",
                             /*window_class=*/L"PPTSlideShowClass");
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0ULL);

  // FindFullScreenWindow should return non-zero value since a fullscreen
  // slideshow presentation is found.
  EXPECT_NE(fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0),
            0);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasDashesButNoBracket) {
  WindowInfo info = CreateTestPowerPointWindow(
      L"Test Window - Title - PowerPoint", /*window_class=*/L"PPTFrameClass");
  auto fullscreen_ppt_handler = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  CreateTestPowerPointWindow(L"PowerPoint Slide Show - Test Window - Title",
                             /*window_class=*/L"PPTSlideShowClass");
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0ULL);

  // FindFullScreenWindow should return non-zero value since a fullscreen
  // slideshow presentation is found.
  EXPECT_NE(fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0),
            0);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenSlideShowTitleHasBrokenNestedBracket) {
  WindowInfo info = CreateTestPowerPointWindow(
      L"Test Window - Title - PowerPoint", /*window_class=*/L"PPTFrameClass");
  auto fullscreen_ppt_handler = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  CreateTestPowerPointWindow(L"PowerPoint Slide Show - [Test Window - Title",
                             /*window_class=*/L"PPTSlideShowClass");
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0ULL);

  // FindFullScreenWindow should return zero since a fullscreen
  // slideshow presentation is not found.
  EXPECT_EQ(fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0),
            0);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenWindowTitleHasNoPowerPoint) {
  WindowInfo info = CreateTestPowerPointWindow(
      L"Test Window Title", /*window_class=*/L"PPTFrameClass");
  auto fullscreen_ppt_handler = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  CreateTestPowerPointWindow(L"PowerPoint Slide Show - [Test Window Title]",
                             /*window_class=*/L"PPTSlideShowClass");
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0ULL);

  // FindFullScreenWindow should return non-zero value since a fullscreen
  // slideshow presentation is found.
  EXPECT_NE(fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0),
            0);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasNoPowerPoint) {
  WindowInfo info = CreateTestPowerPointWindow(
      L"Test Window Title - PowerPoint", /*window_class=*/L"PPTFrameClass");
  auto fullscreen_ppt_handler = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  CreateTestPowerPointWindow(L"Slide Show - [Test Window Title]",
                             /*window_class=*/L"PPTSlideShowClass");
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0ULL);

  // FindFullScreenWindow should return non-zero value since a fullscreen
  // slideshow presentation is found.
  EXPECT_NE(fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0),
            0);
}
}  // namespace webrtc
