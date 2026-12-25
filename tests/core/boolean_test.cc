#include "core/geometry/boolean.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

MeshPtr Moved(const Mesh& mesh, const Vec3d& offset) {
  std::vector<Vec3f> vertices;
  for (const Vec3f& v : mesh.vertices()) {
    vertices.push_back(ToFloat(ToDouble(v) + offset));
  }
  return std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {mesh.triangles().begin(), mesh.triangles().end()}));
}

BooleanResult MustCombine(const Mesh& first, const Mesh& second, BooleanOperation operation) {
  auto result = Combine(first, second, operation);
  EXPECT_TRUE(std::holds_alternative<BooleanResult>(result));
  return std::holds_alternative<BooleanResult>(result) ? std::get<BooleanResult>(std::move(result))
                                                       : BooleanResult{};
}

double VolumeOf(const Mesh& first, const Mesh& second, BooleanOperation operation) {
  const BooleanResult result = MustCombine(first, second, operation);
  return result.mesh ? SolidVolume(*result.mesh).value_or(-1) : 0;
}

Vec3d Normal(const Mesh& mesh, const Triangle& t) {
  const auto v = mesh.vertices();
  const Vec3d a = ToDouble(v[t[0]]);
  return Cross(ToDouble(v[t[1]]) - a, ToDouble(v[t[2]]) - a);
}

TEST(CombineTest, GivesTheExpectedVolumes) {
  const MeshPtr a = MakeBox({10, 10, 10});
  const MeshPtr b = Moved(*a, {5, 0, 0});
  EXPECT_NEAR(VolumeOf(*a, *b, BooleanOperation::kMerge), 1500, 0.01);
  EXPECT_NEAR(VolumeOf(*a, *b, BooleanOperation::kSubtract), 500, 0.01);
  EXPECT_NEAR(VolumeOf(*a, *b, BooleanOperation::kIntersect), 500, 0.01);
}

TEST(CombineTest, SaysWhichTriangleEachNewOneCameFrom) {
  const MeshPtr box = MakeBox({20, 20, 20});
  const MeshPtr ball = Moved(*MakeSphere(6, 32, 16), {0, 0, 14});
  const BooleanResult result = MustCombine(*box, *ball, BooleanOperation::kSubtract);
  ASSERT_TRUE(result.mesh);
  ASSERT_EQ(result.origins.size(), result.mesh->triangles().size());

  std::size_t from_ball = 0;
  for (std::size_t i = 0; i < result.origins.size(); ++i) {
    const TriangleOrigin origin = result.origins[i];
    const Mesh& source = origin.from_second ? *ball : *box;
    ASSERT_LT(origin.triangle, source.triangles().size());
    // It must lie in the plane of its origin. The walls of the hole face the other way.
    const Triangle& source_triangle = source.triangles()[origin.triangle];
    const Vec3d normal = Normalized(Normal(source, source_triangle));
    const Vec3d point = ToDouble(source.vertices()[source_triangle[0]]);
    for (const std::uint32_t vertex : result.mesh->triangles()[i]) {
      EXPECT_NEAR(Dot(normal, ToDouble(result.mesh->vertices()[vertex]) - point), 0, 1e-3);
    }
    const double facing = Dot(normal, Normal(*result.mesh, result.mesh->triangles()[i]));
    EXPECT_TRUE(origin.from_second ? facing <= 1e-6 : facing >= -1e-6);
    from_ball += origin.from_second ? 1U : 0U;
  }
  EXPECT_GT(from_ball, 0U);
  EXPECT_LT(from_ball, result.origins.size());
}

TEST(CombineTest, HandlesFacesThatLieExactlyOnEachOther) {
  const MeshPtr a = MakeBox({10, 10, 10});
  // Side by side: the shared wall disappears.
  EXPECT_NEAR(VolumeOf(*a, *Moved(*a, {10, 0, 0}), BooleanOperation::kMerge), 2000, 0.01);
  // A hole that ends exactly at both surfaces must leave no thin skin.
  EXPECT_NEAR(VolumeOf(*a, *MakeBox({4, 4, 10}), BooleanOperation::kSubtract), 840, 0.01);
  EXPECT_NEAR(VolumeOf(*a, *a, BooleanOperation::kMerge), 1000, 0.01);
}

TEST(CombineTest, GivesNoMeshWhenNothingIsLeft) {
  const MeshPtr a = MakeBox({10, 10, 10});
  EXPECT_EQ(MustCombine(*a, *a, BooleanOperation::kSubtract).mesh, nullptr);
  EXPECT_EQ(MustCombine(*a, *Moved(*a, {50, 0, 0}), BooleanOperation::kIntersect).mesh, nullptr);
}

TEST(CombineTest, HandlesNearlyIdenticalSpheres) {
  const MeshPtr a = MakeSphere(10, 64, 32);
  const double whole = SolidVolume(*a).value_or(0);
  for (const double offset : {1e-6, 1e-4, 1e-2}) {
    const MeshPtr b = Moved(*a, {offset, offset / 3, 0});
    EXPECT_NEAR(VolumeOf(*a, *b, BooleanOperation::kMerge), whole, whole * 0.01) << offset;
    EXPECT_NEAR(VolumeOf(*a, *b, BooleanOperation::kSubtract), 0, whole * 0.01) << offset;
  }
}

TEST(CombineTest, HandlesALongChainOfCuts) {
  MeshPtr plate = MakeBox({100, 100, 5});
  // Holes overlap their neighbors, and their walls line up.
  for (int i = 0; i < 40; ++i) {
    const MeshPtr hole = Moved(*MakeBox({4, 4, 5}), {-40.0 + 2 * i, 0, 0});
    plate = MustCombine(*plate, *hole, BooleanOperation::kSubtract).mesh;
    ASSERT_TRUE(plate);
  }
  EXPECT_NEAR(SolidVolume(*plate).value_or(0), 50000 - (78 + 4) * 4 * 5, 0.5);
}

TEST(CombineTest, HandlesVeryThinAndFarAwayShapes) {
  const MeshPtr sheet = Moved(*MakeBox({200, 200, 0.001}), {0, 0, 5});
  const MeshPtr box = MakeBox({10, 10, 10});
  EXPECT_NEAR(VolumeOf(*box, *sheet, BooleanOperation::kSubtract), 999.9, 0.1);
  // Floats are only exact to about 0.06 mm here.
  const Vec3d far{1e6, 0, 0};
  EXPECT_NEAR(
      VolumeOf(*Moved(*box, far), *Moved(*box, far + Vec3d{5, 0, 0}), BooleanOperation::kMerge),
      1500, 30);
}

TEST(CombineTest, RefusesAMeshWithAHoleAndSaysWhichOne) {
  const MeshPtr box = MakeBox({10, 10, 10});
  std::vector<Triangle> triangles(box->triangles().begin(), box->triangles().end());
  triangles.pop_back();
  const MeshPtr open = std::get<MeshPtr>(
      Mesh::Create({box->vertices().begin(), box->vertices().end()}, std::move(triangles)));
  EXPECT_EQ(std::get<BooleanError>(Combine(*open, *box, BooleanOperation::kMerge)),
            BooleanError::kFirstNotSolid);
  EXPECT_EQ(std::get<BooleanError>(Combine(*box, *open, BooleanOperation::kMerge)),
            BooleanError::kSecondNotSolid);
  EXPECT_FALSE(SolidVolume(*open).has_value());
}

}  // namespace
}  // namespace mulciber
