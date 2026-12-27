#include "core/document/measure.h"

#include <gtest/gtest.h>

#include <numbers>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

Part PartOf(MeshPtr mesh, const Vec3d& moved = {}, PartRole role = PartRole::kNormal) {
  Part part;
  part.mesh = std::move(mesh);
  part.role = role;
  part.transform = Matrix4::Translation(moved);
  return part;
}

Scene SceneOf(const std::vector<Part>& objects) {
  Scene scene;
  std::uint64_t id = 1;
  for (const Part& part : objects) {
    scene.objects.push_back({ObjectId{id++}, "A", {part}, {{}}});
  }
  return scene;
}

MeasuredThing Thing(std::uint64_t object) { return {{}, InstanceId{ObjectId{object}, 0}}; }

MeasuredThing Face(const Vec3d& point, const Vec3d& direction) {
  Feature feature;
  feature.kind = Feature::Kind::kFace;
  feature.point = point;
  feature.direction = Normalized(direction);
  feature.surface = {{point, point, point}};
  return {feature, {}};
}

MeasuredThing Hole(const Vec3d& middle, const Vec3d& axis, double length) {
  Feature feature;
  feature.kind = Feature::Kind::kRound;
  feature.point = middle;
  feature.direction = Normalized(axis);
  feature.length = length;
  feature.sweep_degrees = 360;
  return {feature, {}};
}

MeasuredThing Corner(const Vec3d& point) {
  Feature feature;
  feature.kind = Feature::Kind::kCorner;
  feature.point = point;
  feature.surface = {{point, point, point}};
  return {feature, {}};
}

Measurement Between(const MeasuredThing& a, const MeasuredThing& b, const Scene& scene = {}) {
  return MeasureBetween(scene, a, b).value_or(Measurement{});
}

TEST(MeasureTest, KnowsTheVolumeAndTheSurfaceOfSimpleShapes) {
  Scene scene = SceneOf({PartOf(MakeBox({10, 20, 30})), PartOf(MakeSphere(10, 200, 100))});
  Amounts box = MeasureAmounts(scene, {{ObjectId{1}, 0}});
  EXPECT_NEAR(box.volume_mm3, 6000, 1e-3);
  EXPECT_NEAR(box.area_mm2, 2200, 1e-3);
  const Amounts sphere = MeasureAmounts(scene, {{ObjectId{2}, 0}});
  EXPECT_NEAR(sphere.volume_mm3, 4000 * std::numbers::pi / 3, 5);
  EXPECT_NEAR(sphere.area_mm2, 400 * std::numbers::pi, 1);
  const Amounts both = MeasureAmounts(scene, {{ObjectId{1}, 0}, {ObjectId{2}, 0}});
  EXPECT_NEAR(both.volume_mm3, box.volume_mm3 + sphere.volume_mm3, 1e-6);

  // Mirrored and scaled, and with parts that aren't printed.
  scene.objects[0].instances[0].transform.at(0, 0) = -2;
  scene.objects[0].parts.push_back(PartOf(MakeBox({1, 1, 1}), {}, PartRole::kModifier));
  box = MeasureAmounts(scene, {{ObjectId{1}, 0}});
  EXPECT_NEAR(box.volume_mm3, 12000, 1e-3);
  EXPECT_NEAR(box.area_mm2, 2 * (20 * 20 + 20 * 30 + 20 * 30), 1e-3);
  EXPECT_FALSE(box.has_negative_parts);
  scene.objects[0].parts[1].role = PartRole::kNegative;
  EXPECT_TRUE(MeasureAmounts(scene, {{ObjectId{1}, 0}}).has_negative_parts);
}

TEST(MeasureTest, FindsTheShortestLineBetweenObjects) {
  const Scene scene =
      SceneOf({PartOf(MakeBox({10, 10, 10})), PartOf(MakeSphere(5, 64, 33), {20, 0, 0})});
  const Measurement measured = Between(Thing(1), Thing(2), scene);
  EXPECT_NEAR(measured.nearest.Distance(), 10, 0.02);
  EXPECT_NEAR(measured.nearest.on_first.x, 5, 1e-6);
  EXPECT_NEAR(measured.nearest.on_second.x, 15, 0.02);
  EXPECT_FALSE(measured.angle_degrees.has_value());

  const Measurement from_corner = Between(Corner({5, 5, 14}), Thing(1), scene);
  EXPECT_NEAR(from_corner.nearest.Distance(), 4, 1e-9);
  EXPECT_FALSE(MeasureBetween(scene, Thing(1), Thing(2), [] { return true; }).has_value());
}

TEST(MeasureTest, KnowsTheAngleBetweenFaces) {
  const auto angle = [](const Vec3d& a, const Vec3d& b) {
    return Between(Face({}, a), Face({}, b)).angle_degrees.value_or(-1);
  };
  EXPECT_NEAR(angle({0, 0, 1}, {1, 0, 0}), 90, 1e-9);
  EXPECT_NEAR(angle({0, 0, 1}, {0, 0, -1}), 0, 1e-9);
  EXPECT_NEAR(angle({0, 0, 1}, {0, 0, 1}), 0, 1e-9);
  // The sides of a nut, and of a sharp wedge.
  const double sixty = std::numbers::pi / 3;
  EXPECT_NEAR(angle({1, 0, 0}, {std::cos(sixty), std::sin(sixty), 0}), 120, 1e-9);
  EXPECT_NEAR(angle({0, 0, -1}, {0, std::sin(sixty / 2), std::cos(sixty / 2)}), 30, 1e-9);
}

TEST(MeasureTest, ParallelFacesHaveADistanceAlsoIfTheyAreBesideEachOther) {
  const Measurement stairs = Between(Face({0, 0, 0}, {0, 0, 1}), Face({30, 0, 7}, {0, 0, 1}));
  EXPECT_NEAR(stairs.between_planes_mm.value_or(-1), 7, 1e-9);
  EXPECT_GT(stairs.nearest.Distance(), 30);
  EXPECT_FALSE(Between(Face({}, {0, 0, 1}), Face({}, {1, 0, 0})).between_planes_mm.has_value());
}

TEST(MeasureTest, LineBetweenOppositeFacesIsWhereTheyWereClicked) {
  MeasuredThing low = Face({3, 2, 0}, {0, 0, 1});
  low.feature.surface = {Facet{{{0, 0, 0}, {10, 0, 0}, {0, 10, 0}}}};
  MeasuredThing high = Face({4, 1, 7}, {0, 0, -1});
  high.feature.surface = {Facet{{{0, 0, 7}, {10, 0, 7}, {0, 10, 7}}}};
  const Measurement measured = Between(low, high);
  EXPECT_NEAR(measured.nearest.on_first.x, 4, 1e-9);
  EXPECT_NEAR(measured.nearest.on_second.y, 1, 1e-9);
  EXPECT_NEAR(measured.nearest.Distance(), 7, 1e-9);
  // If that place is beside the other face, where the other was clicked.
  high.feature.point = {9, 9, 7};
  EXPECT_NEAR(Between(low, high).nearest.on_first.x, 3, 1e-9);
}

TEST(MeasureTest, HolesAreMeasuredFromTheirMiddles) {
  const MeasuredThing low = Hole({0, 0, 5}, {0, 0, 1}, 10);
  const MeasuredThing high = Hole({30, 40, 35}, {0, 0, -1}, 10);
  // Also if one is higher.
  EXPECT_NEAR(Between(low, high).nearest.Distance(), 50, 1e-9);
  EXPECT_NEAR(Between(low, high).angle_degrees.value_or(-1), 0, 1e-9);
  const Measurement to_corner = Between(Corner({3, 4, 90}), low);
  EXPECT_NEAR(to_corner.nearest.Distance(), 5, 1e-9);
  EXPECT_NEAR(to_corner.nearest.on_first.x, 3, 1e-9);
  // Across, they are nearest where one passes the other.
  const Measurement across = Between(low, Hole({0, 8, 5}, {1, 0, 0}, 40));
  EXPECT_NEAR(across.nearest.Distance(), 8, 1e-9);
  EXPECT_NEAR(across.angle_degrees.value_or(-1), 90, 1e-9);
}

}  // namespace
}  // namespace mulciber
