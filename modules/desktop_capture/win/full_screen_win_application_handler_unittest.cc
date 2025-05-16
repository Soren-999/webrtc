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
  void CreateEditorWindow(const WCHAR* title) {
    WindowInfo info =
        CreateTestPowerPointWindow(title, /*window_class=*/L"PPTFrameClass");
    // Create the FullScreenPowerPointHandler using the editor WindowInfo.
    fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
        /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  }

  WindowInfo CreateSlideShowWindow(const WCHAR* title) {
    return CreateTestPowerPointWindow(title,
                                      /*window_class=*/L"screenClass");
  }

  DesktopCapturer::SourceId SlideShowSourceFoundForTheEditor() {
    DesktopCapturer::SourceList window_list;
    EXPECT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
    EXPECT_GT(window_list.size(), 0u);
    // FindFullScreenWindow should return a non-zero value when a fullscreen
    // slideshow presentation is found. It returns 0 when it fails to find a
    // corresponding fullscreen presentation.
    return fullscreen_ppt_handler_->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0);
  }

  std::unique_ptr<FullScreenPowerPointHandler> fullscreen_ppt_handler_;
};

TEST_F(FullScreenWinApplicationHandlerTest, FullScreenWindowFoundForEditor) {
  CreateEditorWindow(/*title=*/L"Test Window Title - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test Window Title]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasExtraSpaces) {
  CreateEditorWindow(/*title=*/L" Test  Window  Title  - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [ Test  Window  Title ]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

// This can happen in older PowerPoint versions, where FullScreen slideshow
// title did not had brackets around the document name.
TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasNoBrackets) {
  CreateEditorWindow(/*title=*/L"Test Window Title - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - Test Window Title");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasUnevenlySpacedDashes) {
  CreateEditorWindow(/*title=*/L"Test -Window - Title - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test -Window - Title]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

// This can happen in older PowerPoint versions, where FullScreen slideshow
// title did not had brackets around the document name.
TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasDashesButNoBrackets) {
  CreateEditorWindow(/*title=*/L"Test Window - Title - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - Test Window - Title");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasMatchingBrackets) {
  CreateEditorWindow(/*title=*/L"[Test Window - Title] - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [[Test Window - Title]]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasAFrontRightBracket) {
  CreateEditorWindow(/*title=*/L"[Test Window - Title - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [[Test Window - Title]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasABackRightBracket) {
  CreateEditorWindow(/*title=*/L"Test Window - Title[ - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test Window - Title[]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasAFrontLeftBracket) {
  CreateEditorWindow(/*title=*/L"]Test Window - Title - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - []Test Window - Title]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasABackLeftBracket) {
  CreateEditorWindow(/*title=*/L"Test Window - Title] - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test Window - Title]]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasMismatchingBrackets) {
  CreateEditorWindow(/*title=*/L"]Test Window - Title[ - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - []Test Window - Title[]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasOnlyLeftBrackets) {
  CreateEditorWindow(/*title=*/L"[[Test Window - Title[ - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [[[Test Window - Title[]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasOnlyRightBrackets) {
  CreateEditorWindow(/*title=*/L"]Test Window - Title]] - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - []Test Window - Title]]]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasNestedBrackets) {
  CreateEditorWindow(/*title=*/L"[[Test Window - Title]] - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [[[Test Window - Title]]]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasNestedBracketsInFront) {
  CreateEditorWindow(/*title=*/L"[[Test] Window - Title] - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [[[Test] Window - Title]]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasNestedBracketsInBack) {
  CreateEditorWindow(/*title=*/L"[Test Window - [Title]] - PowerPoint");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [[Test Window - [Title]]]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorWindowHasNoPowerPointInTitle) {
  CreateEditorWindow(/*title=*/L"Test Window Title");
  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test Window Title]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowWindowHasNoPowerPointInTitle) {
  CreateEditorWindow(/*title=*/L"Test Window Title - PowerPoint");
  WindowInfo slide_show_info =
      CreateSlideShowWindow(/*title=*/L"Slide Show - [Test Window Title]");

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenEditorWindowHasWrongWindowClass) {
  // Create editor window with class name "WrongClass" instead of
  // "PPTFrameClass".
  WindowInfo info = CreateTestPowerPointWindow(
      /*window_title=*/L"Test Window Title - PowerPoint",
      /*window_class=*/L"WrongClass");
  fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));

  WindowInfo slide_show_info = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test Window Title]");

  EXPECT_NE(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenFullScreenPPTHandlerUsesSlideShowWindow) {
  // Create editor window without a corresonding FullScreenPowerPointHandler.
  CreateTestPowerPointWindow(/*window_title=*/L"Test Window Title - PowerPoint",
                             /*window_class=*/L"PPTFrameClass");

  // Create FullScreenPowerPointHandler using the slide show WindowInfo.
  WindowInfo slide_show_info = CreateTestPowerPointWindow(
      /*window_title=*/L"PowerPoint Slide Show - [Test Window Title]",
      /*window_class=*/L"screenClass");
  fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(slide_show_info.hwnd));

  EXPECT_NE(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(slide_show_info.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       CorrectFullScreenWindowFoundWhenMultipleSlideShowsHaveSimilarTitles) {
  CreateEditorWindow(/*title=*/L"Test Window - Title - PowerPoint");
  WindowInfo correct_slide_show_title = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test Window - Title]");
  WindowInfo wrong_slide_show_title_with_extra_space = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test Window -  Title]");
  WindowInfo wrong_slide_show_title_with_no_dash = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test Window Title]");
  WindowInfo wrong_slide_show_title_with_wrong_dash = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test - Window Title]");
  EXPECT_NE(correct_slide_show_title.hwnd,
            wrong_slide_show_title_with_extra_space.hwnd);
  EXPECT_NE(correct_slide_show_title.hwnd,
            wrong_slide_show_title_with_no_dash.hwnd);
  EXPECT_NE(correct_slide_show_title.hwnd,
            wrong_slide_show_title_with_wrong_dash.hwnd);

  EXPECT_EQ(SlideShowSourceFoundForTheEditor(),
            reinterpret_cast<intptr_t>(correct_slide_show_title.hwnd));
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowsFoundWhenMultipleEditorsAndSlideShowsExist) {
  WindowInfo editor_with_dashes_info = CreateTestPowerPointWindow(
      /*window_title=*/L"Test - Window - Title - PowerPoint",
      /*window_class=*/L"PPTFrameClass");
  auto fullscreen_handler_for_editor_with_dashes =
      std::make_unique<FullScreenPowerPointHandler>(
          /*source_id=*/reinterpret_cast<intptr_t>(
              editor_with_dashes_info.hwnd));

  WindowInfo editor_with_broken_nested_brackets_info =
      CreateTestPowerPointWindow(
          /*window_title=*/L"[[Test Window]] Title] - PowerPoint",
          /*window_class=*/L"PPTFrameClass");
  auto fullscreen_handler_for_editor_with_broken_nested_brackets =
      std::make_unique<FullScreenPowerPointHandler>(
          /*source_id=*/reinterpret_cast<intptr_t>(
              editor_with_broken_nested_brackets_info.hwnd));

  WindowInfo editor_with_spaces_info = CreateTestPowerPointWindow(
      /*window_title=*/L"Test  Window  Title - PowerPoint",
      /*window_class=*/L"PPTFrameClass");
  auto fullscreen_handler_for_editor_with_spaces =
      std::make_unique<FullScreenPowerPointHandler>(
          /*source_id=*/reinterpret_cast<intptr_t>(
              editor_with_spaces_info.hwnd));

  WindowInfo slide_show_title_with_dashes = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test - Window - Title]");
  WindowInfo slide_show_title_with_broken_nested_brackets =
      CreateSlideShowWindow(
          /*title=*/L"PowerPoint Slide Show - [[[Test Window]] Title]]");
  WindowInfo slide_show_title_with_spaces = CreateSlideShowWindow(
      /*title=*/L"PowerPoint Slide Show - [Test  Window  Title]");

  DesktopCapturer::SourceList window_list;
  EXPECT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0u);

  EXPECT_EQ(fullscreen_handler_for_editor_with_dashes->FindFullScreenWindow(
                window_list,
                /*timestamp=*/0),
            reinterpret_cast<intptr_t>(slide_show_title_with_dashes.hwnd));
  EXPECT_EQ(fullscreen_handler_for_editor_with_broken_nested_brackets
                ->FindFullScreenWindow(window_list,
                                       /*timestamp=*/0),
            reinterpret_cast<intptr_t>(
                slide_show_title_with_broken_nested_brackets.hwnd));
  EXPECT_EQ(fullscreen_handler_for_editor_with_spaces->FindFullScreenWindow(
                window_list,
                /*timestamp=*/0),
            reinterpret_cast<intptr_t>(slide_show_title_with_spaces.hwnd));
}

}  // namespace webrtc
