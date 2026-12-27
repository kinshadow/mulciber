#include "core/document/snap_levels.h"

#include <gtest/gtest.h>

#include <utility>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

Object MakeObject(ObjectId id, const Vec3d& size, const Vec3d& position) {
  Part part;
  part.mesh = MakeBox(size);
  return {id, "Object", {std::move(part)}, {{0, Matrix4::Translation(position)}}};
}

// A box of 10 mm at 100, whose sides are at 95 and 105.
SnapLevels LevelsOfABox() {
  Scene scene;
  scene.objects = {MakeObject(ObjectId{1}, {10, 10, 10}, {100, 0, 0})};
  return FindSnapLevels(scene, {});
}

// 4 mm wide, with its sides at -2 and 2.
constexpr Bounds kMoved{{-2, -2, 0}, {2, 2, 4}};

TEST(SnapLevelsTest, SidesGoToSidesAndMiddlesToMiddles) {
  const SnapLevels levels = LevelsOfABox();
  const auto snapped = [&](double movement) {
    const auto snap = SnappedToLevel(levels, kMoved, Axis::kX, movement, 1);
    return snap ? snap->movement : -1;
  };
  EXPECT_NEAR(snapped(92.6), 93, 1e-9);    // The right side touches the left one.
  EXPECT_NEAR(snapped(97.5), 97, 1e-9);    // Both left sides.
  EXPECT_NEAR(snapped(99.6), 100, 1e-9);   // Both middles.
  EXPECT_NEAR(snapped(106.4), 107, 1e-9);  // The left side touches the right one.
  EXPECT_EQ(snapped(95), -1);              // Nothing is near.
}

TEST(SnapLevelsTest, StepsCountToo) {
  // A plate of 40 mm with a block on it, as one object. Its top is at 5 mm.
  Scene scene;
  Object object = MakeObject(ObjectId{1}, {40, 40, 5}, {0, 0, 0});
  Part block;
  block.mesh = MakeBox({10, 10, 20});
  object.parts.push_back(std::move(block));
  scene.objects = {std::move(object)};
  const SnapLevels levels = FindSnapLevels(scene, {});
  const auto snap = SnappedToLevel(levels, kMoved, Axis::kZ, 5.3, 1);
  ASSERT_TRUE(snap);
  EXPECT_NEAR(snap->movement, 5, 1e-6);
}

TEST(SnapLevelsTest, LeavesOutWhatItIsTold) {
  Scene scene;
  scene.objects = {MakeObject(ObjectId{1}, {10, 10, 10}, {100, 0, 0}),
                   MakeObject(ObjectId{2}, {10, 10, 10}, {50, 0, 0})};
  const SnapLevels levels = FindSnapLevels(scene, {{ObjectId{1}, 0}});
  ASSERT_EQ(levels.others.size(), 1U);
  EXPECT_NEAR(levels.others[0].minimum.x, 45, 1e-6);
}

TEST(SnapLevelsTest, OfObjectsInLineTheNearestIsShown) {
  Scene scene;
  scene.objects = {MakeObject(ObjectId{1}, {10, 10, 10}, {100, 200, 0}),
                   MakeObject(ObjectId{2}, {10, 10, 10}, {100, 20, 0}),
                   MakeObject(ObjectId{3}, {10, 10, 10}, {100, -100, 0})};
  const auto snap = SnappedToLevel(FindSnapLevels(scene, {}), kMoved, Axis::kX, 97.2, 1);
  ASSERT_TRUE(snap);
  EXPECT_EQ(snap->level.other, 1U);
}

}  // namespace
}  // namespace mulciber
