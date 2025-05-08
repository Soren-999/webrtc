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

#include "modules/desktop_capture/win/test_support/test_window.h"
#include "modules/desktop_capture/win/window_capture_utils.h"
#include "test/gtest.h"

namespace webrtc {

WindowInfo CreateTestPowerPointWindow(const WCHAR* window_title,
                                      const WCHAR* window_class) {
  return CreateTestWindow(window_title, /*height=*/240, /*width=*/320,
                          /*extended_styles=*/0, window_class);
}

class FullScreenWinApplicationHandlerTest : public ::testing::Test {
 public:
  void CreatePowerPointEditorAndSlideShow(const WCHAR* editor_title,
                                          const WCHAR* slide_show_title) {
    // Create the PowerPoint editor window.
    WindowInfo info = CreateTestPowerPointWindow(
        editor_title, /*window_class=*/L"PPTFrameClass");
    fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
        /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));

    // Create the PowerPoint slide show window.
    CreateTestPowerPointWindow(slide_show_title,
                               /*window_class=*/L"PPTSlideShowClass");
  }

  bool IsWindowListPopulated() {
    GetWindowList(GetWindowListFlags::kNone, &window_list_);
    return window_list_.size() > 0;
  }

  bool IsSlideShowFoundForTheEditor() {
    // FindFullScreenWindow should return a non-zero value when a fullscreen
    // slideshow presentation is found.
    return fullscreen_ppt_handler_->FindFullScreenWindow(window_list_,
                                                         /*timestamp=*/0) != 0;
  }

  std::unique_ptr<FullScreenPowerPointHandler> fullscreen_ppt_handler_;

 private:
  DesktopCapturer::SourceList window_list_;
};

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasNestedBrackets) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window Title]");
  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasExtraSpaces) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L" Test  Window  Title  - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - [ Test  Window  Title ]");
  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasNoBrackets) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - Test Window Title");
  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasDashesAndNestedBracket) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test -Window - Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test -Window - Title]");
  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasDashesButNoBracket) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window - Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - Test Window - Title");
  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenSlideShowTitleHasBrokenNestedBracket) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window - Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window - Title");
  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_FALSE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorWindowHasNoPowerPointInTitle) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window Title",
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window Title]");
  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowWindowHasNoPowerPointInTitle) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*slide_show_title=*/L"Slide Show - [Test Window Title]");
  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenSlideShowWindowHasDifferentWindowClass) {
  // Create the PowerPoint editor window.
  WindowInfo info = CreateTestPowerPointWindow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*window_class=*/L"NotTheRightClass");
  fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));

  // Create the PowerPoint slide show window.
  CreateTestPowerPointWindow(
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window Title]",
      /*window_class=*/L"PPTSlideShowClass");

  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_FALSE(IsSlideShowFoundForTheEditor());
}

TEST_F(
    FullScreenWinApplicationHandlerTest,
    FullScreenWindowNotFoundWhenFullScreenPowerPointHandlerUsesSlideShowWindow) {
  // Create the PowerPoint editor window.
  CreateTestPowerPointWindow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*window_class=*/L"PPTFrameClass");

  // Create the PowerPoint slide show window.
  WindowInfo info = CreateTestPowerPointWindow(
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window Title]",
      /*window_class=*/L"PPTSlideShowClass");

  // Create the FullScreenPowerPointHandler using the SlideShow WindowInfo.
  fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));

  ASSERT_TRUE(IsWindowListPopulated());
  EXPECT_FALSE(IsSlideShowFoundForTheEditor());
}
}  // namespace webrtc
