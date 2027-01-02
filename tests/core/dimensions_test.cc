#include "core/document/dimensions.h"

#include <gtest/gtest.h>

#include <array>
#include <cstddef>
#include <optional>
#include <utility>

#include "core/document/arrange.h"
#include "core/document/organize.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kLeft{1};
constexpr ObjectId kRight{2};

Object Box(ObjectId id, double size, const Vec3d& place) {
  const Primitive box{PrimitiveShape::kBox, {size, size, size}, 0, 0};
  Part part;
  part.name = "Box";
  part.mesh = MakePrimitive(box);
  part.primitive = box;
  return {id, "Box", {part}, {{0, Matrix4::Translation(place)}}};
}

// Two boxes of 10 mm with 20 mm between them, measured from side to side.
Scene TwoBoxes() {
  Scene scene;
  scene.objects = {Box(kLeft, 10, {0, 0, 0}), Box(kRight, 10, {30, 0, 0})};
  const std::array<InstanceId, 2> owners = {InstanceId{kLeft, 0}, InstanceId{kRight, 0}};
  std::array<Feature, 2> faces;
  faces[0].kind = Feature::Kind::kFace;
  faces[0].direction = {1, 0, 0};
  faces[1].kind = Feature::Kind::kFace;
  faces[1].direction = {-1, 0, 0};
  const Measurement measured{{{5, 0, 5}, {25, 0, 5}}, 20, 0};
  return WithDimension(scene, DimensionBetween(scene, faces, owners, measured));
}

// What the first dimension says, or -1 if there is none to be seen.
double Shown(const Scene& scene) {
  if (scene.dimensions.empty()) {
    return -1;
  }
  const auto line = LineOf(scene, scene.dimensions[0]);
  return line ? line->Length() : -1;
}

double ShownAfter(const Scene& before, Scene after) {
  return Shown(WithDimensionsFollowing(before, std::move(after)));
}

TEST(DimensionsTest, FollowsWhatMoves) {
  const Scene scene = TwoBoxes();
  EXPECT_NEAR(Shown(scene), 20, 1e-9);
  Scene moved = scene;
  moved.objects[1].instances[0].transform = Matrix4::Translation({37, 4, 2});
  // Straight between the planes, with a line beside it to the face.
  EXPECT_NEAR(ShownAfter(scene, moved), 27, 1e-9);
  const auto line = LineOf(moved, moved.dimensions[0]);
  ASSERT_TRUE(line && line->extension);
  EXPECT_NEAR(Length((*line->extension)[1] - (*line->extension)[0]), Length({0, 4, 2}), 1e-9);
  // If the faces aren't parallel any more, it is from point to point.
  const auto turned = Transformed(scene, {{kRight, 0}}, RotationAround(Axis::kZ, 30, {25, 0, 0}));
  ASSERT_TRUE(turned);
  EXPECT_NEAR(ShownAfter(scene, *turned), 20, 1e-9);
  EXPECT_FALSE(LineOf(*turned, turned->dimensions[0])->extension);
}

TEST(DimensionsTest, HiddenObjectsHaveNone) {
  const Scene scene = TwoBoxes();
  EXPECT_FALSE(LineOf(WithHidden(scene, {{kLeft, 0}}, true), scene.dimensions[0]));
}

TEST(DimensionsTest, GoesWithItsObject) {
  const Scene scene = TwoBoxes();
  EXPECT_EQ(ShownAfter(scene, Without(scene, {{kRight, 0}})), -1);
}

TEST(DimensionsTest, StaysAtItsCopyWhenOthersAreDeleted) {
  Scene scene = TwoBoxes();
  auto& copies = scene.objects[1].instances;
  copies.insert(copies.begin(), {0, Matrix4::Translation({0, 80, 0})});
  scene.dimensions[0].ends[1].copy.index = 1;
  ASSERT_NEAR(Shown(scene), 20, 1e-9);
  EXPECT_NEAR(ShownAfter(scene, Without(scene, {{kRight, 0}})), 20, 1e-9);
  EXPECT_EQ(ShownAfter(scene, Without(scene, {{kRight, 1}})), -1);
}

TEST(DimensionsTest, FollowsTheSizeOfAPrimitive) {
  const Scene scene = TwoBoxes();
  Scene wider = scene;
  wider.objects[0] = Box(kLeft, 16, {0, 0, 0});
  EXPECT_NEAR(ShownAfter(scene, wider), 17, 1e-9);
}

TEST(DimensionsTest, StaysInPlaceWhenTheMeshChanges) {
  const Scene scene = TwoBoxes();
  // The same box from now on counts its coordinates from a corner, and isn't a primitive.
  Scene other = scene;
  Object& changed = other.objects[0];
  changed.parts[0].ForgetSettings();
  changed.parts[0].mesh = MakeBox({10, 10, 9});
  changed.parts[0].transform = Matrix4::Translation({5, 5, 0});
  changed.instances[0].transform = Matrix4::Translation({-5, -5, 0});
  EXPECT_NEAR(ShownAfter(scene, other), 20, 1e-9);
  // The face that was measured is gone.
  changed.parts[0].mesh = MakeBox({7, 10, 10});
  EXPECT_EQ(ShownAfter(scene, other), -1);
}

TEST(DimensionsTest, MovesIntoAGroup) {
  const Scene scene = TwoBoxes();
  const auto grouped = Grouped(scene, {{kLeft, 0}, {kRight, 0}}, "Both", ObjectId{9});
  ASSERT_TRUE(grouped);
  const Scene after = WithDimensionsFollowing(scene, grouped->scene);
  EXPECT_NEAR(Shown(after), 20, 1e-6);
}

TEST(DimensionsTest, UndoBringsThemBack) {
  Document document;
  document.Reset(TwoBoxes());
  ASSERT_NEAR(Shown(*document.scene()), 20, 1e-9);
  const InstanceId right = document.scene()->dimensions[0].ends[1].copy;
  document.Commit("Delete", Without(*document.scene(), {right}));
  EXPECT_TRUE(document.scene()->dimensions.empty());
  document.Undo();
  EXPECT_NEAR(Shown(*document.scene()), 20, 1e-9);
}

TEST(DimensionsTest, MeasuresSingleThings) {
  const Scene scene = TwoBoxes();
  Feature edge;
  edge.kind = Feature::Kind::kEdge;
  edge.point = {5, 5, 5};
  edge.length = 10;
  const auto length = DimensionOf(scene, edge, {kLeft, 0});
  ASSERT_TRUE(length);
  EXPECT_NEAR(LineOf(scene, *length)->Length(), 10, 1e-9);
  EXPECT_TRUE(IsAttached(scene, *length));
  Feature circle;
  circle.kind = Feature::Kind::kCircle;
  circle.radius = 3;
  circle.sweep_degrees = 360;
  const auto diameter = DimensionOf(scene, circle, {kLeft, 0});
  ASSERT_TRUE(diameter);
  EXPECT_EQ(diameter->kind, Dimension::Kind::kDiameter);
  EXPECT_NEAR(LineOf(scene, *diameter)->Length(), 6, 1e-9);
  Feature corner;
  corner.kind = Feature::Kind::kCorner;
  EXPECT_FALSE(DimensionOf(scene, corner, {kLeft, 0}));
}

}  // namespace
}  // namespace mulciber
