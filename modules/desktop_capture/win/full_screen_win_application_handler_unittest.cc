/*
 *  Copyright (c) 2017 The WebRTC project authors. All Rights Reserved.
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

namespace webrtc {


struct FullScreenPowerPointStringTestParameters {
  const WCHAR* window_title;
  const WCHAR* slide_show_title;
};

class FullScreenWinApplicationHandlerTest: public ::testing::TestWithParam<FullScreenPowerPointStringTestParameters> {
 public:
  FullScreenWinApplicationHandlerTest() = default;

  FullScreenWinApplicationHandlerTest(
      const FullScreenWinApplicationHandlerTest&) = delete;
  FullScreenWinApplicationHandlerTest& operator=(
      const FullScreenWinApplicationHandlerTest&) = delete;

  //     void AddNativeWindow(std::string title) {
  //         webrtc::DesktopCapturer::Source window;
  //         window.id = 0;
  //         window.title = title;
  //         window_list_.push_back(window);
  //     }

  //   webrtc::DesktopCapturer::SourceList window_list_;
};
// This test cannot ensure GetScreenListFromDeviceNames() won't reorder the
// devices in its output, since the device name is missing.
TEST_P(FullScreenWinApplicationHandlerTest,
     GetScreenListFromDeviceNamesAndGetIndex) {

  FullScreenPowerPointStringTestParameters test_params = GetParam();
  // AddNativeWindow(/*title=*/"Test window");
  // add this manually on windows device on wednesday by displaying class name
  // for powerpoint vs office.
//   const WCHAR kWindowTitle[] = L"Test Window Title - PowerPoint";
//   const WCHAR kSlideShowWindowTitle[] =
//       L"PowerPoint Slide Show - [Test Window Title]";
  const WCHAR kWindowClass[] = L"PPTFrameClass";
  const WCHAR kWindowClass2[] = L"PPTFrameClassTwo";

  WindowInfo info = CreateTestWindow(test_params.window_title, kWindowClass);
  auto result = std::make_unique<FullScreenPowerPointHandler>(
      /*source_id=*/reinterpret_cast<intptr_t>(info.hwnd));
  RTC_LOG(LS_ERROR) << "info.hwnd " << reinterpret_cast<intptr_t>(info.hwnd);
  // might have to change the class nme here or change the type of window
  WindowInfo info2 = CreateTestWindow(test_params.slide_show_title, kWindowClass2);
  RTC_LOG(LS_ERROR) << "info2.hwnd " << reinterpret_cast<intptr_t>(info2.hwnd);
  DesktopCapturer::SourceList window_list;
  ASSERT_TRUE(GetWindowList(GetWindowListFlags::kNone, &window_list));
  RTC_LOG(LS_ERROR) << "window_list.size(), " << window_list.size();
  EXPECT_EQ(window_list.size(), 0ULL);

  DesktopCapturer::SourceId full_screen_id =
      result->FindFullScreenWindow(window_list, /*timestamp=*/0);
  EXPECT_NE(result->FindFullScreenWindow(window_list, /*timestamp=*/0), 0);    
  RTC_LOG(LS_ERROR) << "full_screen_id " << full_screen_id;

  //   const std::vector<std::string> device_names = {
  //       "\\\\.\\DISPLAY0",
  //       "\\\\.\\DISPLAY1",
  //       "\\\\.\\DISPLAY2",
  //   };
  //   DesktopCapturer::SourceList screens;
  //   ASSERT_TRUE(ScreenCapturerWinDirectx::GetScreenListFromDeviceNames(
  //       device_names, &screens));
  //   ASSERT_EQ(device_names.size(), screens.size());

  //   for (size_t i = 0; i < screens.size(); i++) {
  //     ASSERT_EQ(ScreenCapturerWinDirectx::GetIndexFromScreenId(screens[i].id,
  //                                                              device_names),
  //               static_cast<int>(i));
  //   }
}


INSTANTIATE_TEST_SUITE_P(All,
                         FullScreenWinApplicationHandlerTest,
                         ::testing::Values(
                        FullScreenPowerPointStringTestParameters{
                            .window_title = L"Test Window Title - PowerPoint",
                            .slide_show_title = L"PowerPoint Slide Show - [Test Window Title]"}, 
                        FullScreenPowerPointStringTestParameters{
                            .window_title = L"Test Window Title  - PowerPoint",
                            .slide_show_title = L"PowerPoint Slide Show - [Test Window Title ]"}, 
                        FullScreenPowerPointStringTestParameters{
                            .window_title = L"Test Window Title - PowerPoint",
                            .slide_show_title = L"PowerPoint Slide Show - Test Window Title"}, 
                        FullScreenPowerPointStringTestParameters{
                            .window_title = L"Test Window - Title - PowerPoint",
                            .slide_show_title = L"PowerPoint Slide Show - [Test Window - Title]"}, 
                        FullScreenPowerPointStringTestParameters{
                            .window_title = L"Test Window - Title - PowerPoint",
                            .slide_show_title = L"PowerPoint Slide Show - Test Window - Title"}
                            ));

}  // namespace webrtc
