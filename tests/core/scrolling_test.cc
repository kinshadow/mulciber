#include "core/input/scrolling.h"

#include <gtest/gtest.h>

namespace mulciber {
namespace {

constexpr ScrollMeans kDetect = ScrollMeans::kDetect;

TEST(ScrollDetectorTest, NotchesAreAWheelAndFineStepsATrackpad) {
  ScrollDetector detector(true);
  EXPECT_EQ(detector.KindOf({.y = 120, .milliseconds = 0}, kDetect), ScrollKind::kWheel);
  EXPECT_EQ(detector.KindOf({.y = -240, .milliseconds = 10}, kDetect), ScrollKind::kWheel);
  EXPECT_EQ(detector.KindOf({.y = 7, .milliseconds = 2000}, kDetect), ScrollKind::kTwoFingers);
  // A fast movement can have any step.
  EXPECT_EQ(detector.KindOf({.y = 120, .milliseconds = 2010}, kDetect), ScrollKind::kTwoFingers);
  EXPECT_EQ(detector.KindOf({.y = 120, .milliseconds = 2400}, kDetect), ScrollKind::kTwoFingers);
  // After a pause, it is the wheel again.
  EXPECT_EQ(detector.KindOf({.y = 120, .milliseconds = 4000}, kDetect), ScrollKind::kWheel);
  EXPECT_EQ(detector.KindOf({.x = -3, .milliseconds = 9000}, kDetect), ScrollKind::kTwoFingers);
}

TEST(ScrollDetectorTest, TheSystemIsBelievedWhereItKnows) {
  ScrollDetector detector(false);
  EXPECT_EQ(detector.KindOf({.y = 7}, kDetect), ScrollKind::kWheel);
  EXPECT_EQ(detector.KindOf({.is_from_trackpad = true, .y = 120}, kDetect),
            ScrollKind::kTwoFingers);
  EXPECT_EQ(detector.KindOf({.y = 120}, kDetect), ScrollKind::kWheel);
}

TEST(ScrollDetectorTest, TheUserDecidesExceptWhenPinching) {
  ScrollDetector detector(true);
  EXPECT_EQ(detector.KindOf({.y = 7}, ScrollMeans::kWheel), ScrollKind::kWheel);
  EXPECT_EQ(detector.KindOf({.y = 120}, ScrollMeans::kTrackpad), ScrollKind::kTwoFingers);
  EXPECT_EQ(detector.KindOf({.is_pinch = true, .y = 7}, ScrollMeans::kWheel), ScrollKind::kPinch);
}

}  // namespace
}  // namespace mulciber
