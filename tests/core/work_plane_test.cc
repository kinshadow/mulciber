#include "core/document/work_plane.h"

#include <gtest/gtest.h>

#include <optional>
#include <utility>

#include "core/document/arrange.h"
#include "core/document/part_edit.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kBox{1};

void ExpectNear(const Vec3d& actual, const Vec3d& expected) {
  EXPECT_NEAR(actual.x, expected.x, 1e-6);
  EXPECT_NEAR(actual.y, expected.y, 1e-6);
  EXPECT_NEAR(actual.z, expected.z, 1e-6);
}

Object MakeObject(ObjectId id, const Vec3d& size, const Matrix4& transform) {
  Part part;
  part.mesh = MakeBox(size);
  return {id, "Object", {std::move(part)}, {{0, transform}}};
}

Scene MakeScene() {
  Scene scene;
  scene.objects = {MakeObject(kBox, {20, 20, 20}, Matrix4::Translation({100, 100, 0}))};
  return scene;
}

TEST(WorkPlaneTest, OnAWallXIsLevelAndYGoesUp) {
  const Matrix4 front = FrameOnFace({1, 2, 3}, {0, -1, 0});
  ExpectNear(front.TransformPoint({}), {1, 2, 3});
  ExpectNear(front.TransformVector({1, 0, 0}), {1, 0, 0});
  ExpectNear(front.TransformVector({0, 1, 0}), {0, 0, 1});
  ExpectNear(front.TransformVector({0, 0, 1}), {0, -1, 0});
  const Matrix4 top = FrameOnFace({}, {0, 0, 1});
  EXPECT_EQ(top, Matrix4());
  // Seen from below, so that it isn't mirrored.
  const Matrix4 bottom = FrameOnFace({}, {0, 0, -1});
  ExpectNear(bottom.TransformVector({0, 1, 0}), {0, -1, 0});
}

TEST(WorkPlaneTest, HeightAndAnglesAreFromTheFace) {
  WorkPlane plane{.start = FrameOnFace({0, 0, 5}, {0, 0, 1}), .height_mm = 2};
  ExpectNear(plane.Frame().TransformPoint({1, 0, 0}), {1, 0, 7});
  plane.turn_degrees = 90;
  ExpectNear(plane.Frame().TransformPoint({1, 0, 0}), {0, 1, 7});
  plane.turn_degrees = 0;
  plane.lean_x_degrees = 90;
  ExpectNear(plane.Frame().TransformVector({0, 0, 1}), {0, -1, 0});
}

TEST(WorkPlaneTest, NewThingsStandOnThePlaneBesideEachOther) {
  Scene scene = MakeScene();
  // The right side of the box, which the box itself doesn't stand on.
  const Matrix4 plane = FrameOnFace({110, 100, 10}, {1, 0, 0});
  const MeshPtr mesh = MakeBox({4, 4, 6});
  const Instance first = PlaceOnPlane(scene, mesh->bounds(), plane);
  scene.objects.push_back(MakeObject(ObjectId{2}, {4, 4, 6}, first.transform));
  const Bounds there = scene.WorldBounds(scene.objects[1], first);
  ExpectNear(there.minimum, {110, 98, 8});
  ExpectNear(there.maximum, {116, 102, 12});
  const Instance second = PlaceOnPlane(scene, mesh->bounds(), plane);
  const Bounds beside = scene.WorldBounds(scene.objects[1], second);
  EXPECT_NEAR(beside.minimum.x, 110, 1e-6);
  EXPECT_GT(Length(beside.center() - there.center()), 8.9);
}

TEST(WorkPlaneTest, HandlesHaveTheAxesOfThePlane) {
  const Scene scene = MakeScene();
  const Matrix4 plane = FrameOnFace({110, 100, 10}, {1, 0, 0});
  const Selection selection = {{kBox, 0}};
  ArrangeOptions options{.plane = plane};
  Matrix4 frame = MakeFrames(scene, selection, options).begin()->second;
  ExpectNear(frame.TransformPoint({}), {100, 100, 10});
  ExpectNear(frame.TransformVector({0, 0, 1}), {1, 0, 0});
  options.uses_object_axes = true;
  frame = MakeFrames(scene, selection, options).begin()->second;
  ExpectNear(frame.TransformVector({0, 0, 1}), {0, 0, 1});
}

TEST(WorkPlaneTest, HolesGoIntoThePlane) {
  const Matrix4 plane = FrameOnFace({110, 100, 10}, {1, 0, 0});
  const auto result = WithHole(MakeScene(), {kBox, 0}, PrimitiveShape::kCylinder, "Hole", plane);
  ASSERT_TRUE(result);
  const Object& object = result->scene.objects[0];
  const Part& hole = object.parts.at(result->part);
  const Bounds bounds =
      hole.mesh->BoundsAfter(result->scene.WorldTransform(object.instances[0]) * hole.transform);
  EXPECT_NEAR(bounds.center().x, 110, 1e-4);
  EXPECT_NEAR(bounds.center().z, 10, 1e-4);
  EXPECT_LT(bounds.minimum.x, 106);
}

}  // namespace
}  // namespace mulciber
