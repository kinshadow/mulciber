#include "core/document/hollow.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <numbers>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/primitives.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

Part PartOf(MeshPtr mesh, const Vec3d& at = {}, PartRole role = PartRole::kNormal) {
  Part part;
  part.role = role;
  part.mesh = std::move(mesh);
  part.transform = Matrix4::Translation(at);
  return part;
}

Scene SceneOf(std::vector<Part> parts, const std::vector<Matrix4>& copies) {
  Scene scene;
  scene.plates.emplace_back();
  Object object{.id = ObjectId{1}, .name = "Case", .parts = std::move(parts), .instances = {}};
  for (const Matrix4& copy : copies) {
    object.instances.push_back({.transform = copy});
  }
  scene.objects.push_back(std::move(object));
  return scene;
}

Matrix4 Scaled(double x, double y, double z) {
  Matrix4 result;
  result.at(0, 0) = x;
  result.at(1, 1) = y;
  result.at(2, 2) = z;
  return result;
}

ObjectCavity CavityOf(const Scene& scene, double wall, std::size_t copy = 0) {
  SolidProgress progress;
  auto result = FindCavity(scene, {ObjectId{1}, copy}, wall, progress);
  return std::get<ObjectCavity>(std::move(result));
}

Scene Hollowed(const Scene& scene, const ObjectCavity& cavity, const HollowRequest& request = {}) {
  SolidProgress progress;
  return std::get<Scene>(WithCavity(scene, cavity, request, progress));
}

double Volume(const Scene& scene, std::size_t part = 0) {
  return VolumeOf(*scene.objects.front().parts.at(part).mesh);
}

TEST(HollowTest, TakesTheInsideOutOfAllCopies) {
  const Scene scene = SceneOf({PartOf(MakeBox({30, 30, 30}))},
                              {Matrix4::Translation({50, 50, 0}), Matrix4::Translation({9, 9, 0})});
  const Scene result = Hollowed(scene, CavityOf(scene, 2));
  ASSERT_EQ(result.objects.size(), 1U);
  EXPECT_EQ(result.objects[0].name, "Case");
  EXPECT_EQ(result.objects[0].instances, scene.objects[0].instances);
  EXPECT_NEAR(Volume(result), 27000 - 26 * 26 * 26, 100);
  EXPECT_EQ(result.objects[0].parts[0].mesh->bounds(), scene.objects[0].parts[0].mesh->bounds());
}

TEST(HollowTest, MeasuresTheWallOnTheChosenCopy) {
  const Scene scene = SceneOf({PartOf(MakeBox({10, 10, 10}))}, {Matrix4(), Scaled(3, 4, 5)});
  const ObjectCavity cavity = CavityOf(scene, 2, 1);
  EXPECT_NEAR(cavity.space.volume_mm3, 26 * 36 * 46, 26 * 36 * 46 * 0.005);
  // In the smaller one, it is as much smaller.
  EXPECT_NEAR(Volume(Hollowed(scene, cavity)), 1000 - 26.0 * 36 * 46 / 60, 5);
}

TEST(HollowTest, PartsThatTouchHaveNoWallBetweenThem) {
  Scene scene = SceneOf({PartOf(MakeBox({20, 20, 10})), PartOf(MakeBox({20, 20, 10}), {0, 0, 10})},
                        {Matrix4()});
  scene.objects[0].parts[0].color = Color{255, 0, 0, 255};
  scene.objects[0].parts[1].color = Color{0, 0, 255, 255};
  const Scene result = Hollowed(scene, CavityOf(scene, 2));
  ASSERT_EQ(result.objects[0].parts.size(), 2U);
  EXPECT_NEAR(Volume(result, 0), 4000 - 16 * 16 * 8, 20);
  EXPECT_NEAR(Volume(result, 1), 4000 - 16 * 16 * 8, 20);
  EXPECT_EQ(result.objects[0].parts[0].color, scene.objects[0].parts[0].color);
  EXPECT_EQ(result.objects[0].parts[1].color, scene.objects[0].parts[1].color);
}

TEST(HollowTest, HolesOfTheObjectStayAndGetWalls) {
  const Scene scene = SceneOf({PartOf(MakeBox({40, 40, 20})),
                               PartOf(MakeBox({10, 10, 30}), {0, 0, -5}, PartRole::kNegative)},
                              {Matrix4()});
  const Scene result = Hollowed(scene, CavityOf(scene, 2));
  ASSERT_EQ(result.objects[0].parts.size(), 2U);
  EXPECT_EQ(result.objects[0].parts[1], scene.objects[0].parts[1]);
  const double round = (14 * 14 - 10 * 10 - 4 * 10 * 2) * (1 - std::numbers::pi / 4);
  EXPECT_NEAR(Volume(result), 40 * 40 * 20 - (36 * 36 - 14 * 14 + round) * 16, 100);
}

TEST(HollowTest, DrainHolesGoIntoTheCavityAndNotFurther) {
  const Scene scene = SceneOf({PartOf(MakeBox({30, 30, 30}))}, {Matrix4()});
  const ObjectCavity cavity = CavityOf(scene, 3);
  const Scene plain = Hollowed(scene, cavity);
  const DrainHole side{.point = {15, 0, 15}, .outward = {1, 0, 0}};
  EXPECT_NEAR(DrainDepth(cavity, side, 20).value_or(0), 3, 0.1);
  const Scene result =
      Hollowed(scene, cavity, {.drains = {side, DrainAtBottom(cavity)}, .drain_width_mm = 4});
  const double hole = std::numbers::pi * 4 * 3;
  EXPECT_NEAR(Volume(plain) - Volume(result), 2 * hole, 1);
}

TEST(HollowTest, TheBottomDrainIsBelowTheMiddle) {
  const Scene scene =
      SceneOf({PartOf(MakeBox({30, 20, 30}))}, {Matrix4::Translation({100, 100, 7})});
  const DrainHole hole = DrainAtBottom(CavityOf(scene, 2));
  // The edges of the cavity aren't quite sharp.
  EXPECT_NEAR(hole.point.x, 100, 0.5);
  EXPECT_NEAR(hole.point.y, 100, 0.5);
  EXPECT_NEAR(hole.point.z, 7, 1e-4);
  EXPECT_EQ(hole.outward, (Vec3d{0, 0, -1}));
}

TEST(HollowTest, ADrainThatMeetsNoCavityIsLeftOut) {
  const Scene scene = SceneOf({PartOf(MakeBox({30, 30, 30}))}, {Matrix4()});
  const ObjectCavity cavity = CavityOf(scene, 3);
  // Along the wall, and one that would be too long.
  const DrainHole along{.point = {14, 0, 30}, .outward = {0, 0, 1}};
  EXPECT_FALSE(DrainDepth(cavity, along, 20));
  EXPECT_FALSE(DrainDepth(cavity, {.point = {0, 0, -30}, .outward = {0, 0, -1}}, 20));
  EXPECT_NEAR(Volume(Hollowed(scene, cavity, {.drains = {along}})), Volume(Hollowed(scene, cavity)),
              1e-3);
}

TEST(HollowTest, KeepsColorsOfTriangles) {
  Scene scene = SceneOf({PartOf(MakeBox({30, 30, 30}))}, {Matrix4()});
  Part& part = scene.objects[0].parts[0];
  const Color green{0, 255, 0, 255};
  SurfaceColors colors;
  colors.corners.push_back({.triangle = 0, .colors = {green, green, green}});
  part.surface = std::make_shared<const SurfaceColors>(colors);
  const Scene result = Hollowed(scene, CavityOf(scene, 2));
  const Part& hollow = result.objects[0].parts[0];
  ASSERT_NE(hollow.surface, nullptr);
  double area = 0;
  for (const SurfaceColors::Corners& corners : hollow.surface->corners) {
    if (corners.colors[0] == green) {
      const Triangle& t = hollow.mesh->triangles()[corners.triangle];
      const auto at = [&](std::size_t k) { return ToDouble(hollow.mesh->vertices()[t.at(k)]); };
      area += Length(Cross(at(1) - at(0), at(2) - at(0))) / 2;
    }
  }
  EXPECT_NEAR(area, 450, 0.5);
}

TEST(HollowTest, SaysWhatIsWrong) {
  SolidProgress progress;
  const InstanceId copy{ObjectId{1}, 0};
  const Scene thin = SceneOf({PartOf(MakeBox({30, 30, 3}))}, {Matrix4()});
  EXPECT_EQ(std::get<CavityError>(FindCavity(thin, copy, 2, progress)), CavityError::kNoRoom);
  Shape open = BoxShape({0, 0, 0}, {20, 20, 20});
  open.triangles.pop_back();
  const Scene broken = SceneOf({PartOf(open.ToMesh())}, {Matrix4()});
  EXPECT_EQ(std::get<CavityError>(FindCavity(broken, copy, 2, progress)), CavityError::kNotSolid);
  progress.Cancel();
  const Scene box = SceneOf({PartOf(MakeBox({30, 30, 30}))}, {Matrix4()});
  EXPECT_EQ(std::get<CavityError>(FindCavity(box, copy, 2, progress)), CavityError::kCanceled);
}

}  // namespace
}  // namespace mulciber
