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

#include "modules/desktop_capture/win/test_support/test_window.h"
#include "modules/desktop_capture/win/window_capture_utils.h"
#include "test/gtest.h"

namespace webrtc {

// TODOTODOTODO: !!!! Let's remove this.
WindowInfo CreateTestPowerPointWindow(const WCHAR* window_title,
                                      const WCHAR* window_class) {
  return CreateTestWindow(window_title, /*height=*/240, /*width=*/320,
                          /*extended_styles=*/0, window_class);
}

class FullScreenWinApplicationHandlerTest : public ::testing::Test {
 public:
  // TODOTODOTODO: !!!! take in document title and craete windoe title name for
  // it
  void CreateEditorWindow(const WCHAR* title,
                          const WCHAR* window_class = L"PPTFrameClass") {
    editor_window_info_ =
        CreateTestPowerPointWindow(title, /*window_class=*/L"PPTFrameClass");
    fullscreen_ppt_handler_ = std::make_unique<FullScreenPowerPointHandler>(
        reinterpret_cast<DesktopCapturer::SourceId>(editor_window_info_.hwnd));
  }

  // TODOTODOTODO: !!!!    // can we make this a public variable?
  // this can be void and we can use slide_show_window_info_.hwnd in the tests.
  HWND CreateSlideShowWindow(const WCHAR* title) {
    slide_show_window_info_ =
        CreateTestPowerPointWindow(title, /*window_class=*/L"screenClass");
    return slide_show_window_info_.hwnd;
  }

  // TODOTODOTODO: !!!! // Why don't we just return 0 here?
  HWND FindFullScreenWindow(
      FullScreenPowerPointHandler* fullscreen_ppt_handler = nullptr) {
    DesktopCapturer::SourceList window_list;
    EXPECT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
    EXPECT_GT(window_list.size(), 0u);  // Otherwise, faulty test.

    if (!fullscreen_ppt_handler) {
      fullscreen_ppt_handler = fullscreen_ppt_handler_.get();
    }
    const DesktopCapturer::SourceId window =
        fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                     /*timestamp=*/0);
    // return window != 0 ? std::make_optional(
    return reinterpret_cast<HWND>(window);
    // ) : std::nullopt;
  }

  void TearDown() override {
    DestroyTestWindow(editor_window_info_);
    DestroyTestWindow(slide_show_window_info_);
  }

  WindowInfo editor_window_info_;
  WindowInfo slide_show_window_info_;
  std::unique_ptr<FullScreenPowerPointHandler> fullscreen_ppt_handler_;
};

TEST_F(FullScreenWinApplicationHandlerTest, FullScreenWindowFoundForEditor) {
  CreateEditorWindow(L"My - Title - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My - Title]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasExtraSpaces) {
  CreateEditorWindow(L"My  Title  - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My  Title ]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

// This can happen in older PowerPoint versions, where FullScreen slideshow
// title did not had brackets around the document name.
TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasNoBrackets) {
  CreateEditorWindow(L"My - Title - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - My - Title");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasUnevenlySpacedDashes) {
  CreateEditorWindow(L"My -Test - Title - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My -Test - Title]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

// This can happen in older PowerPoint versions, where FullScreen slideshow
// title did not had brackets around the document name.
TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowTitleHasDashesButNoBrackets) {
  CreateEditorWindow(L"My - Title - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - My - Title");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasMatchingBrackets) {
  CreateEditorWindow(L"[My - Title] - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [[My - Title]]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasAFrontRightBracket) {
  CreateEditorWindow(L"[My - Title - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [[My - Title]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasABackRightBracket) {
  CreateEditorWindow(L"My - Title[ - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My - Title[]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasAFrontLeftBracket) {
  CreateEditorWindow(L"]My - Title - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - []My - Title]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasABackLeftBracket) {
  CreateEditorWindow(L"My - Title] - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My - Title]]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasMismatchingBrackets) {
  CreateEditorWindow(L"]My - Title[ - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - []My - Title[]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasOnlyLeftBrackets) {
  CreateEditorWindow(L"[[My - Title[ - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [[[My - Title[]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasOnlyRightBrackets) {
  CreateEditorWindow(L"]My - Title]] - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - []My - Title]]]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasNestedBrackets) {
  CreateEditorWindow(L"[[My - Title]] - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [[[My - Title]]]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasNestedBracketsInFront) {
  CreateEditorWindow(L"[[My] - Title] - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [[[My] - Title]]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorTitleHasNestedBracketsInBack) {
  CreateEditorWindow(L"[My - [Title]] - PowerPoint");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [[My - [Title]]]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenEditorWindowHasNoPowerPointInTitle) {
  CreateEditorWindow(L"My - Title");
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My - Title]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowFoundWhenSlideShowWindowHasNoPowerPointInTitle) {
  CreateEditorWindow(L"My - Title - PowerPoint");
  HWND slide_show_handle = CreateSlideShowWindow(L"Slide Show - [My - Title]");

  EXPECT_EQ(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenEditorWindowHasWrongWindowClass) {
  // Create editor window with class name "WrongClass" instead of
  // "PPTFrameClass".
  CreateEditorWindow(L"My - Title - PowerPoint",
                     /*window_class=*/L"WrongClass");

  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My - Title]");

  EXPECT_NE(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowNotFoundWhenFullScreenPPTHandlerUsesSlideShowWindow) {
  CreateEditorWindow(L"My - Title - PowerPoint");

  // Create FullScreenPowerPointHandler using the slide show WindowInfo.
  HWND slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My - Title]");
  fullscreen_ppt_handler_.reset(new FullScreenPowerPointHandler(
      reinterpret_cast<DesktopCapturer::SourceId>(slide_show_handle)));

  EXPECT_NE(FindFullScreenWindow(), slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       CorrectFullScreenWindowFoundWhenMultipleSlideShowsHaveSimilarTitles) {
  CreateEditorWindow(L"My - Title - PowerPoint");
  HWND correct_slide_show_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My - Title]");
  HWND wrong_slide_show_with_extra_space_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My -  Title]");
  HWND wrong_slide_show_with_no_dash_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My Title]");
  HWND wrong_slide_show_with_wrong_dash_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My Title -]");
  EXPECT_NE(correct_slide_show_handle,
            wrong_slide_show_with_extra_space_handle);
  EXPECT_NE(correct_slide_show_handle, wrong_slide_show_with_no_dash_handle);
  EXPECT_NE(correct_slide_show_handle, wrong_slide_show_with_wrong_dash_handle);

  EXPECT_EQ(FindFullScreenWindow(), correct_slide_show_handle);
}

TEST_F(FullScreenWinApplicationHandlerTest,
       FullScreenWindowsFoundWhenMultipleEditorsAndSlideShowsExist) {
  WindowInfo editor_with_dash_info =
      CreateTestPowerPointWindow(L"My - Title - PowerPoint",
                                 /*window_class=*/L"PPTFrameClass");
  auto fullscreen_handler_for_editor_with_dash =
      std::make_unique<FullScreenPowerPointHandler>(
          reinterpret_cast<DesktopCapturer::SourceId>(
              editor_with_dash_info.hwnd));

  WindowInfo editor_with_broken_nested_brackets_info =
      CreateTestPowerPointWindow(L"[[My Title] - PowerPoint",
                                 /*window_class=*/L"PPTFrameClass");
  auto fullscreen_handler_for_editor_with_broken_nested_brackets =
      std::make_unique<FullScreenPowerPointHandler>(
          reinterpret_cast<DesktopCapturer::SourceId>(
              editor_with_broken_nested_brackets_info.hwnd));

  WindowInfo editor_with_spaces_info =
      CreateTestPowerPointWindow(L"My  Ttile - PowerPoint",
                                 /*window_class=*/L"PPTFrameClass");
  auto fullscreen_handler_for_editor_with_spaces =
      std::make_unique<FullScreenPowerPointHandler>(
          reinterpret_cast<DesktopCapturer::SourceId>(
              editor_with_spaces_info.hwnd));

  HWND slide_show_with_dash_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My - Title]");
  HWND slide_show_with_broken_nested_brackets_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [[[My Title]]");
  HWND slide_show_with_spaces_handle =
      CreateSlideShowWindow(L"PowerPoint Slide Show - [My  Ttile]");

  EXPECT_EQ(FindFullScreenWindow(fullscreen_handler_for_editor_with_dash.get()),
            slide_show_with_dash_handle);
  EXPECT_EQ(
      FindFullScreenWindow(
          fullscreen_handler_for_editor_with_broken_nested_brackets.get()),
      slide_show_with_broken_nested_brackets_handle);
  EXPECT_EQ(
      FindFullScreenWindow(fullscreen_handler_for_editor_with_spaces.get()),
      slide_show_with_spaces_handle);
}

}  // namespace webrtc
