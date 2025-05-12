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
    WindowInfo info = CreateTestPowerPointWindow(
        editor_title, /*window_class=*/L"PPTFrameClass");
    // Create the FullScreenPowerPointHandler using the editor WindowInfo.
    fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
        /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));

    CreateTestPowerPointWindow(slide_show_title,
                               /*window_class=*/L"screenClass");
  }

  bool IsSlideShowFoundForTheEditor() {
    DesktopCapturer::SourceList window_list;
    EXPECT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
    EXPECT_GT(window_list.size(), 0u);
    // FindFullScreenWindow should return a non-zero value when a fullscreen
    // slideshow presentation is found.
    return fullscreen_ppt_handler_->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0) != 0;
  }

  std::unique_ptr<FullScreenPowerPointHandler> fullscreen_ppt_handler_;
};

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasBracketMatching) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window Title]");
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasExtraSpaces) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L" Test  Window  Title  - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - [ Test  Window  Title ]");
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasNoBrackets) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - Test Window Title");
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasDashesAndBracketMatching) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test -Window - Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test -Window - Title]");
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasDashesButNoBrackets) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window - Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - Test Window - Title");
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenSlideShowTitleHasBrokenBracketMatching) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window - Title - PowerPoint",
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window - Title");
  EXPECT_FALSE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorWindowHasNoPowerPointInTitle) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window Title",
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window Title]");
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowWindowHasNoPowerPointInTitle) {
  CreatePowerPointEditorAndSlideShow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*slide_show_title=*/L"Slide Show - [Test Window Title]");
  EXPECT_TRUE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenSlideShowWindowHasDifferentWindowClass) {
  WindowInfo info = CreateTestPowerPointWindow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*window_class=*/L"WrongClass");
  fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));

  CreateTestPowerPointWindow(
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window Title]",
      /*window_class=*/L"screenClass");

  EXPECT_FALSE(IsSlideShowFoundForTheEditor());
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenFullScreenPPTHandlerUsesSlideShowWindow) {
  CreateTestPowerPointWindow(
      /*editor_title=*/L"Test Window Title - PowerPoint",
      /*window_class=*/L"PPTFrameClass");

  WindowInfo info = CreateTestPowerPointWindow(
      /*slide_show_title=*/L"PowerPoint Slide Show - [Test Window Title]",
      /*window_class=*/L"screenClass");
  // Create the FullScreenPowerPointHandler using the slide show WindowInfo.
  fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));

  EXPECT_FALSE(IsSlideShowFoundForTheEditor());
}
}  // namespace webrtc
