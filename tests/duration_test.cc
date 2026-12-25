#include "core/duration.h"

#include <gtest/gtest.h>

#include <chrono>

namespace mulciber {
namespace {

using std::chrono::hours;
using std::chrono::milliseconds;
using std::chrono::seconds;

TEST(FormatDurationTest, RoundsDownToSeconds) {
  EXPECT_EQ(FormatDuration(milliseconds(0)), "0:00");
  EXPECT_EQ(FormatDuration(milliseconds(9'999)), "0:09");
}

TEST(FormatDurationTest, AddsHoursOnlyWhenNeeded) {
  EXPECT_EQ(FormatDuration(seconds(3'599)), "59:59");
  EXPECT_EQ(FormatDuration(seconds(3'600)), "1:00:00");
  EXPECT_EQ(FormatDuration(hours(100) + seconds(61)), "100:01:01");
}

TEST(FormatDurationTest, TreatsNegativeAsZero) {
  EXPECT_EQ(FormatDuration(milliseconds(-5'000)), "0:00");
}

}  // namespace
}  // namespace mulciber
