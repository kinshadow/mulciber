#include "core/document/push.h"

#include <gtest/gtest.h>

#include <numbers>
#include <utility>

#include "core/document/arrange.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kMoving{1};
constexpr ObjectId kStill{2};
const Selection kSelected = {{kMoving, 0}};

Object MakeObject(ObjectId id, MeshPtr mesh, const Matrix4& transform) {
  Part part;
  part.mesh = std::move(mesh);
  return {id, "Object", {std::move(part)}, {{0, transform}}};
}

// Boxes stand on their place, with their middle over it.
Scene TwoBoxes(const Vec3d& second) {
  Scene scene;
  scene.objects = {MakeObject(kMoving, MakeBox({10, 10, 10}), {}),
                   MakeObject(kStill, MakeBox({10, 10, 10}), Matrix4::Translation(second))};
  return scene;
}

MeshPtr Ball(double size) {
  return MakePrimitive({.shape = PrimitiveShape::kSphere, .size = {size, size, size}, .sides = 64});
}

TEST(PushTest, StopsAtTheOtherObject) {
  const Scene scene = TwoBoxes({30, 3, 0});
  const auto distance = DistanceToPush(scene, kSelected, {.direction = {1, 0, 0}});
  ASSERT_TRUE(distance);
  EXPECT_NEAR(*distance, 20, 1e-6);
  EXPECT_FALSE(DistanceToPush(scene, kSelected, {.direction = {-1, 0, 0}}));
  EXPECT_FALSE(DistanceToPush(scene, kSelected, {.direction = {0, 1, 0}}));
  EXPECT_FALSE(DistanceToPush(scene, kSelected, {.direction = {1, 0, 0}, .hidden = {{kStill, 0}}}));
}

TEST(PushTest, TouchingIsNotMovedAndSlidingIsNotStopped) {
  // Side by side, with a third one farther back.
  Scene scene = TwoBoxes({10, 0, 0});
  scene.objects.push_back(
      MakeObject(ObjectId{3}, MakeBox({10, 10, 10}), Matrix4::Translation({0, 25, 0})));
  EXPECT_EQ(DistanceToPush(scene, kSelected, {.direction = {1, 0, 0}}), 0);
  const auto distance = DistanceToPush(scene, kSelected, {.direction = {0, 1, 0}});
  ASSERT_TRUE(distance);
  EXPECT_NEAR(*distance, 15, 1e-6);
}

TEST(PushTest, GoesByTheRealShapeAndNotTheBox) {
  // Two balls beside each other's way. They touch where their middles are 20 mm apart.
  Scene scene;
  scene.objects = {MakeObject(kMoving, Ball(20), {}),
                   MakeObject(kStill, Ball(20), Matrix4::Translation({50, 12, 0}))};
  const auto balls = DistanceToPush(scene, kSelected, {.direction = {1, 0, 0}});
  ASSERT_TRUE(balls);
  EXPECT_NEAR(*balls, 50 - 16, 0.1);

  // The edge of a box that is turned by 45 degrees goes into the side of another.
  scene.objects = {MakeObject(kMoving, MakeBox({10, 10, 10}), RotationAround(Axis::kZ, 45, {})),
                   MakeObject(kStill, MakeBox({10, 10, 10}), Matrix4::Translation({30, 0, 0}))};
  const auto edge = DistanceToPush(scene, kSelected, {.direction = {1, 0, 0}});
  ASSERT_TRUE(edge);
  EXPECT_NEAR(*edge, 25 - 5 * std::numbers::sqrt2, 1e-5);
}

TEST(PushTest, CrossedEdgesTouch) {
  // One leans around x and the other around y, so that no corner touches a face.
  Scene scene;
  scene.objects = {MakeObject(kMoving, MakeBox({40, 10, 10}),
                              Matrix4::Translation({0, 0, 50}) * RotationAround(Axis::kX, 45, {})),
                   MakeObject(kStill, MakeBox({10, 40, 10}), RotationAround(Axis::kY, 45, {}))};
  const auto moving = ExactBounds(scene, kSelected);
  const auto still = ExactBounds(scene, {{kStill, 0}});
  ASSERT_TRUE(moving && still);
  const auto distance =
      DistanceToPush(scene, kSelected, {.direction = {0, 0, -1}, .ground_mm = -100});
  ASSERT_TRUE(distance);
  EXPECT_NEAR(*distance, moving->minimum.z - still->maximum.z, 1e-5);
}

TEST(PushTest, GoesDownToTheGround) {
  Scene scene = TwoBoxes({30, 0, 0});
  scene.objects.at(0).instances.at(0).transform = Matrix4::Translation({0, 0, 7});
  const auto down = DistanceToPush(scene, kSelected, {.direction = {0, 0, -1}});
  ASSERT_TRUE(down);
  EXPECT_NEAR(*down, 7, 1e-6);
}

TEST(PushTest, PassesWhatItIsInsideOf) {
  Scene scene = TwoBoxes({4, 0, 0});
  EXPECT_FALSE(DistanceToPush(scene, kSelected, {.direction = {1, 0, 0}}));
}

TEST(PushTest, MirroredObjectsStopItToo) {
  Scene scene = TwoBoxes({30, 0, 0});
  scene.objects.at(1).instances.at(0).transform =
      Matrix4::Translation({30, 0, 0}) * ScalingAround({-1, 1, 1}, {});
  const auto distance = DistanceToPush(scene, kSelected, {.direction = {1, 0, 0}});
  ASSERT_TRUE(distance);
  EXPECT_NEAR(*distance, 20, 1e-6);
}

}  // namespace
}  // namespace mulciber
