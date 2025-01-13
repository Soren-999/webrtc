#include "rtc_base/add.rs.h"
#include "test/gtest.h"

namespace {

TEST(CppRustAddTest, AddWorks) {
  EXPECT_EQ(webrtc::rust::add(5, 1), 6);
}

}  // namespace
