#include "core/geometry/cavity.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <variant>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/nearest.h"
#include "core/geometry/primitives.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

std::variant<Cavity, CavityError> Make(const MeshPtr& mesh, double wall) {
  SolidProgress progress;
  return MakeCavity(*mesh, wall, progress);
}

// A ball with waves, so with places that bend both ways.
MeshPtr Bumpy(double radius) {
  const MeshPtr ball = MakeSphere(radius, 64, 32);
  std::vector<Vec3f> vertices;
  for (const Vec3f& v : ball->vertices()) {
    const Vec3d p = ToDouble(v) - Vec3d{0, 0, radius};
    const double size = 1 + 0.1 * std::sin(p.x * 6 / radius) * std::cos(p.y * 7 / radius);
    vertices.push_back(ToFloat(p * size));
  }
  const auto triangles = ball->triangles();
  return std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), std::vector<Triangle>(triangles.begin(), triangles.end())));
}

struct Range {
  double least = 1e9;
  double most = 0;
};

// How far places of `inner` are from `outer`: corners, and middles of edges and triangles.
Range DistancesBetween(const Mesh& inner, const Mesh& outer) {
  std::vector<Facet> facets;
  for (const Triangle& t : outer.triangles()) {
    facets.push_back({ToDouble(outer.vertices()[t[0]]), ToDouble(outer.vertices()[t[1]]),
                      ToDouble(outer.vertices()[t[2]])});
  }
  Range result;
  const std::size_t stride = std::max<std::size_t>(inner.triangles().size() / 400, 1);
  for (std::size_t i = 0; i < inner.triangles().size(); i += stride) {
    const Triangle& t = inner.triangles()[i];
    const Vec3d a = ToDouble(inner.vertices()[t[0]]);
    const Vec3d b = ToDouble(inner.vertices()[t[1]]);
    const Vec3d c = ToDouble(inner.vertices()[t[2]]);
    for (const Vec3d& p : {a, (a + b) * 0.5, (a + b + c) * (1.0 / 3)}) {
      double nearest = 1e9;
      for (const Facet& facet : facets) {
        const NearestPoints points = NearestOf(Facet{p, p, p}, facet);
        nearest = std::min(nearest, points.Distance());
      }
      result.least = std::min(result.least, nearest);
      result.most = std::max(result.most, nearest);
    }
  }
  return result;
}

TEST(CavityTest, ABoxHasABoxInside) {
  const auto result = Make(MakeBox({30, 40, 20}), 2);
  ASSERT_TRUE(std::holds_alternative<Cavity>(result));
  const Cavity& cavity = std::get<Cavity>(result);
  EXPECT_NEAR(cavity.volume_mm3, 26 * 36 * 16, 26 * 36 * 16 * 0.005);
  EXPECT_NEAR(cavity.mesh->bounds().minimum.z, 2, cavity.precision_mm + 0.001);
  EXPECT_NEAR(cavity.mesh->bounds().maximum.z, 18, cavity.precision_mm + 0.001);
  EXPECT_LT(cavity.mesh->triangles().size(), 3000U);
}

TEST(CavityTest, WallsAreNeverThinnerThanStated) {
  for (const double wall : {1.5, 4.0}) {
    const MeshPtr outer = Bumpy(15);
    const auto result = Make(outer, wall);
    ASSERT_TRUE(std::holds_alternative<Cavity>(result));
    const Cavity& cavity = std::get<Cavity>(result);
    const Range distances = DistancesBetween(*cavity.mesh, *outer);
    EXPECT_GT(distances.least, wall - cavity.precision_mm) << wall;
    EXPECT_LT(distances.most, wall * 1.15) << wall;
    EXPECT_LT(cavity.precision_mm, wall * 0.05);
  }
}

TEST(CavityTest, ThinPlacesStaySolid) {
  // Two boxes with a rod between them that is as thin as two walls.
  Shape shape = BoxShape({0, 0, 0}, {20, 20, 20});
  const MeshPtr first = shape.ToMesh();
  const MeshPtr rod = BoxShape({10, 8, 8}, {50, 12, 12}).ToMesh();
  const MeshPtr second = BoxShape({40, 0, 0}, {60, 20, 20}).ToMesh();
  auto joined = Combine(*first, *rod, BooleanOperation::kMerge);
  joined = Combine(*std::get<BooleanResult>(joined).mesh, *second, BooleanOperation::kMerge);
  const auto result = Make(std::get<BooleanResult>(joined).mesh, 2);
  ASSERT_TRUE(std::holds_alternative<Cavity>(result));
  EXPECT_NEAR(std::get<Cavity>(result).volume_mm3, 2 * 16 * 16 * 16, 100);
}

TEST(CavityTest, AHoleInsideKeepsAWallAroundIt) {
  const auto tube = Combine(*MakeBox({40, 40, 40}), *BoxShape({-5, -5, 10}, {5, 5, 30}).ToMesh(),
                            BooleanOperation::kSubtract);
  const auto result = Make(std::get<BooleanResult>(tube).mesh, 2);
  ASSERT_TRUE(std::holds_alternative<Cavity>(result));
  // The island has rounded edges.
  const double island = 10.0 * 10 * 20 + 2 * (2 * 10 * 10 + 4 * 10 * 20) +
                        std::numbers::pi * 4 / 4 * (8 * 10 + 4 * 20) + std::numbers::pi * 4 / 3 * 8;
  EXPECT_NEAR(std::get<Cavity>(result).volume_mm3, 36.0 * 36 * 36 - island, 100);
}

TEST(CavityTest, SaysWhenThereIsNoRoom) {
  const auto result = Make(MakeBox({10, 10, 3.9}), 2);
  ASSERT_TRUE(std::holds_alternative<CavityError>(result));
  EXPECT_EQ(std::get<CavityError>(result), CavityError::kNoRoom);
  EXPECT_EQ(std::get<CavityError>(Make(MakeBox({5, 5, 5}), 2)), CavityError::kNoRoom);
}

TEST(CavityTest, RefusesAMeshThatIsNotClosed) {
  Shape shape = BoxShape({0, 0, 0}, {20, 20, 20});
  shape.triangles.pop_back();
  EXPECT_EQ(std::get<CavityError>(Make(shape.ToMesh(), 2)), CavityError::kNotSolid);
}

TEST(CavityTest, CanBeCanceled) {
  SolidProgress progress;
  progress.Cancel();
  const auto result = MakeCavity(*MakeBox({30, 30, 30}), 2, progress);
  EXPECT_EQ(std::get<CavityError>(result), CavityError::kCanceled);
}

}  // namespace
}  // namespace mulciber
