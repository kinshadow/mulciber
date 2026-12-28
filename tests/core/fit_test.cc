#include "core/document/fit.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <memory>
#include <numbers>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/near_surface.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

Part MakePart(MeshPtr mesh, PartRole role = PartRole::kNormal) {
  Part part;
  part.mesh = std::move(mesh);
  part.role = role;
  return part;
}

void AddObject(Scene& scene, std::vector<Part> parts, const Vec3d& position) {
  const ObjectId id{static_cast<std::uint32_t>(scene.objects.size() + 1)};
  scene.objects.push_back({id, "Object", std::move(parts), {{0, Matrix4::Translation(position)}}});
}

// Two cubes of 10 mm with this distance between them.
Scene TwoCubes(double gap) {
  Scene scene;
  AddObject(scene, {MakePart(MakeBox({10, 10, 10}))}, {50, 50, 0});
  AddObject(scene, {MakePart(MakeBox({10, 10, 10}))}, {60 + gap, 50, 0});
  return scene;
}

std::vector<FitPair> Check(const Scene& scene, const FitOptions& options = {}) {
  SolidProgress progress;
  auto result = CheckFit(scene, options, progress);
  EXPECT_TRUE(result.has_value());
  return std::move(result).value_or(std::vector<FitPair>());
}

double AreaOf(const std::vector<Facet>& facets) {
  double area = 0;
  for (const Facet& facet : facets) {
    area += Length(Cross(facet[1] - facet[0], facet[2] - facet[0])) / 2;
  }
  return area;
}

TEST(FitTest, FindsWhatOverlaps) {
  const auto pairs = Check(TwoCubes(-2));
  ASSERT_EQ(pairs.size(), 1U);
  EXPECT_EQ(pairs[0].kind, FitPair::Kind::kOverlap);
  EXPECT_NEAR(pairs[0].overlap_mm3, 200, 1e-3);
  EXPECT_NEAR(AreaOf(pairs[0].surface), 280, 1e-3);
}

TEST(FitTest, TouchingIsNotOverlapping) {
  const auto pairs = Check(TwoCubes(0));
  ASSERT_EQ(pairs.size(), 1U);
  EXPECT_EQ(pairs[0].kind, FitPair::Kind::kTouching);
  EXPECT_EQ(pairs[0].overlap_mm3, 0);
}

TEST(FitTest, ShowsTheAreasThatAreTooNear) {
  const auto pairs = Check(TwoCubes(0.15));
  ASSERT_EQ(pairs.size(), 1U);
  EXPECT_EQ(pairs[0].kind, FitPair::Kind::kNear);
  EXPECT_NEAR(pairs[0].distance_mm, 0.15, 1e-5);
  // Both sides, and a little of the walls around them.
  EXPECT_GT(AreaOf(pairs[0].surface), 199.9);
  EXPECT_LT(AreaOf(pairs[0].surface), 230);
  EXPECT_TRUE(Check(TwoCubes(0.25)).empty());
  EXPECT_EQ(Check(TwoCubes(0.25), {.gap_mm = 0.3}).size(), 1U);
}

TEST(FitTest, APinInAHoleOnlyTouchesTheMaterialAroundIt) {
  const Primitive pin{.shape = PrimitiveShape::kCylinder, .size = {5, 5, 20}, .sides = 64};
  Primitive hole = pin;
  hole.size = {5.6, 5.6, 40};
  Scene scene;
  AddObject(scene,
            {MakePart(MakeBox({20, 20, 20})), MakePart(MakePrimitive(hole), PartRole::kNegative)},
            {50, 50, 0});
  scene.objects[0].parts[1].transform = Matrix4::Translation({0, 0, -10});
  AddObject(scene, {MakePart(MakePrimitive(pin))}, {50, 50, 0});
  EXPECT_TRUE(Check(scene).empty());
  const auto pairs = Check(scene, {.gap_mm = 0.35});
  ASSERT_EQ(pairs.size(), 1U);
  EXPECT_EQ(pairs[0].kind, FitPair::Kind::kNear);
  EXPECT_NEAR(pairs[0].distance_mm, 0.3, 0.01);
  // The walls of both, all around.
  EXPECT_NEAR(AreaOf(pairs[0].surface), std::numbers::pi * (5 + 5.6) * 20, 25);
  // To one side, it goes into the wall.
  scene.objects[1].instances[0].transform = Matrix4::Translation({51, 50, 0});
  const auto overlap = Check(scene);
  ASSERT_EQ(overlap.size(), 1U);
  EXPECT_EQ(overlap[0].kind, FitPair::Kind::kOverlap);
}

TEST(FitTest, SomethingInsideASolidOverlaps) {
  Scene scene;
  AddObject(scene, {MakePart(MakeBox({20, 20, 20}))}, {50, 50, 0});
  AddObject(scene, {MakePart(MakeBox({4, 4, 4}))}, {50, 50, 8});
  const auto pairs = Check(scene);
  ASSERT_EQ(pairs.size(), 1U);
  EXPECT_NEAR(pairs[0].overlap_mm3, 64, 1e-3);
}

TEST(FitTest, OnlyPairsWithTheSelectionCount) {
  Scene scene = TwoCubes(0);
  AddObject(scene, {MakePart(MakeBox({10, 10, 10}))}, {65, 50, 0});
  // The second and the third overlap, which comes first.
  const auto all = Check(scene);
  ASSERT_EQ(all.size(), 2U);
  EXPECT_EQ(all[0].kind, FitPair::Kind::kOverlap);
  const auto chosen = Check(scene, {.selection = {{ObjectId{1}, 0}}});
  ASSERT_EQ(chosen.size(), 1U);
  EXPECT_EQ(chosen[0].kind, FitPair::Kind::kTouching);
  EXPECT_TRUE(Check(scene, {.left_out = {{ObjectId{2}, 0}}}).empty());
}

TEST(FitTest, SaysIfOneIsNotClosed) {
  Scene scene = TwoCubes(0.1);
  const Mesh& cube = *scene.objects[0].parts[0].mesh;
  std::vector<Triangle> triangles(cube.triangles().begin(), cube.triangles().end());
  triangles.pop_back();
  scene.objects[0].parts[0].mesh = std::get<MeshPtr>(
      Mesh::Create(std::vector<Vec3f>(cube.vertices().begin(), cube.vertices().end()), triangles));
  const auto pairs = Check(scene);
  ASSERT_EQ(pairs.size(), 1U);
  EXPECT_FALSE(pairs[0].is_solid);
}

TEST(FitTest, CanBeCanceled) {
  SolidProgress progress;
  progress.Cancel();
  EXPECT_FALSE(CheckFit(TwoCubes(0), {}, progress));
}

TEST(NearSurfaceTest, FindsTheAreaExactly) {
  // Above a large square, a point is 3 mm away.
  const std::vector<Facet> square = {{{{-50, -50, 0}, {50, -50, 0}, {50, 50, 0}}},
                                     {{{-50, -50, 0}, {50, 50, 0}, {-50, 50, 0}}}};
  const std::vector<Facet> point = {{{{0, 0, 3}, {0, 0, 3}, {0, 0, 3}}}};
  const auto found = FindNearSurface(square, point, {.distance_mm = 5, .border_mm = 0.05});
  ASSERT_TRUE(found);
  EXPECT_NEAR(AreaOf(found->facets), std::numbers::pi * 16, 1);
  const auto few =
      FindNearSurface(square, point, {.distance_mm = 5, .border_mm = 0.05, .most_facets = 10});
  ASSERT_TRUE(few);
  EXPECT_TRUE(few->has_more);
  EXPECT_FALSE(
      FindNearSurface(square, point, {.distance_mm = 5, .should_stop = [] { return true; }}));
}

}  // namespace
}  // namespace mulciber
