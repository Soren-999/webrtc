/*
 *  Copyright (c) 2025 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include <string>
#include <vector>

#include "modules/desktop_capture/desktop_capturer.h"
#include "modules/desktop_capture/win/full_screen_win_application_handler.h"
#include "modules/desktop_capture/win/test_support/test_window.h"
#include "modules/desktop_capture/win/window_capture_utils.h"
#include "rtc_base/logging.h"
#include "rtc_base/task_queue_for_test.h"
#include "rtc_base/thread.h"
#include "test/gmock.h"
#include "test/gtest.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

namespace webrtc {

WindowInfo CreateTestPowerPointWindow(const WCHAR* window_title,
                                      const WCHAR* window_class) {
  WindowInfo info;
//   ::GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS |
//                            GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
//                        reinterpret_cast<LPCWSTR>(&WindowProc),
//                        &info.window_instance);

  WNDCLASSEXW wcex;
  memset(&wcex, 0, sizeof(wcex));
  wcex.cbSize = sizeof(wcex);
  wcex.style = CS_NOCLOSE;
  wcex.hInstance = info.window_instance;
//   wcex.lpfnWndProc = &WindowProc;
  wcex.lpszClassName = window_class;
  info.window_class = ::RegisterClassExW(&wcex);

  info.hwnd = ::CreateWindowExW(
      /*dwExStyle=*/0, window_class, window_title, /*dwStyle=*/WS_OVERLAPPED,
      /*X=*/CW_USEDEFAULT,
      /*Y=*/CW_USEDEFAULT, /*nWidth=*/200, /*nHeight=*/300,
      /*parent_window=*/nullptr,
      /*menu_bar=*/nullptr, info.window_instance,
      /*additional_params=*/nullptr);

  ::ShowWindow(info.hwnd, SW_SHOWNORMAL);
  ::UpdateWindow(info.hwnd);
  return info;
}

struct FullScreenPowerPointStringTestParameters {
  const WCHAR* window_title;
  const WCHAR* slide_show_title;
};

class FullScreenWinApplicationHandlerTest
    : public ::testing::TestWithParam<
          FullScreenPowerPointStringTestParameters> {
 public:
  FullScreenWinApplicationHandlerTest() = default;

  FullScreenWinApplicationHandlerTest(
      const FullScreenWinApplicationHandlerTest&) = delete;
  FullScreenWinApplicationHandlerTest& operator=(
      const FullScreenWinApplicationHandlerTest&) = delete;
};

TEST_P(FullScreenWinApplicationHandlerTest,
       GetScreenListFromDeviceNamesAndGetIndex) {
  FullScreenPowerPointStringTestParameters test_params = GetParam();
  WindowInfo info =
      CreateTestPowerPointWindow(test_params.window_title, L"PPTFrameClass");
  auto fullscreen_ppt_handler = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  CreateTestPowerPointWindow(test_params.slide_show_title,
                             L"PPTSlideShowClass");
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  EXPECT_GT(window_list.size(), 0ULL);

  EXPECT_NE(fullscreen_ppt_handler->FindFullScreenWindow(window_list,
                                                         /*timestamp=*/0),
            0);
}

INSTANTIATE_TEST_SUITE_P(
    All,
    FullScreenWinApplicationHandlerTest,
    ::testing::Values(
        FullScreenPowerPointStringTestParameters{
            .window_title = L"Test Window Title - PowerPoint",
            .slide_show_title = L"PowerPoint Slide Show - [Test Window Title]"},
        FullScreenPowerPointStringTestParameters{
            .window_title = L"Test Window Title  - PowerPoint",
            .slide_show_title =
                L"PowerPoint Slide Show - [Test Window Title ]"},
        FullScreenPowerPointStringTestParameters{
            .window_title = L"Test Window Title - PowerPoint",
            .slide_show_title = L"PowerPoint Slide Show - Test Window Title"},
        FullScreenPowerPointStringTestParameters{
            .window_title = L"Test Window - Title - PowerPoint",
            .slide_show_title =
                L"PowerPoint Slide Show - [Test Window - Title]"},
        FullScreenPowerPointStringTestParameters{
            .window_title = L"Test Window - Title - PowerPoint",
            .slide_show_title =
                L"PowerPoint Slide Show - Test Window - Title"}));

}  // namespace webrtc
