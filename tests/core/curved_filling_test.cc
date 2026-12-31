// The curved way to fill holes (AR3).
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <variant>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
#include "core/mesh_ops/runner/repair.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

// Nothing is left where `is_away` says so for the middle of a triangle.
template <typename IsAway>
MeshPtr Without(const Mesh& mesh, const IsAway& is_away) {
  Shape shape;
  shape.vertices.assign(mesh.vertices().begin(), mesh.vertices().end());
  for (const Triangle& t : mesh.triangles()) {
    const Vec3d middle = (ToDouble(shape.vertices[t[0]]) + ToDouble(shape.vertices[t[1]]) +
                          ToDouble(shape.vertices[t[2]])) *
                         (1.0 / 3);
    if (!is_away(middle)) {
      shape.triangles.push_back(t);
    }
  }
  return shape.ToMesh();
}

class CurvedFillingTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("fill_holes") == nullptr) {
      GTEST_SKIP() << "fill_holes isn't in this build";
    }
  }

  static MeshPtr Filled(const MeshPtr& mesh, double is_curved = 1) {
    const RepairScript script = {{"fill_holes", {{"is_curved", is_curved}}}};
    RepairProgress progress;
    MemoryBudget memory;
    auto result = RepairMesh({.mesh = mesh, .script = &script}, progress, memory);
    EXPECT_TRUE(std::holds_alternative<RepairOutcome>(result));
    EXPECT_EQ(memory.used(), 0U);
    const auto& outcome = std::get<RepairOutcome>(result);
    EXPECT_TRUE(outcome.after.is_solid());
    return outcome.mesh;
  }
};

TEST_F(CurvedFillingTest, GoesOnAsTheBallAroundTheHole) {
  const MeshPtr ball = MakeSphere(10, 64, 32);
  const Vec3d middle = ball->bounds().center();
  const auto farthest = [&](const Mesh& mesh) {
    double result = 0;
    for (const Vec3f& vertex : mesh.vertices()) {
      result = std::max(result, std::abs(Length(ToDouble(vertex) - middle) - 10));
    }
    return result;
  };
  // A quarter of its height is gone, and a piece of the side.
  const MeshPtr open = Without(*ball, [&](const Vec3d& p) {
    return p.z - middle.z > 5 || (p.x - middle.x > 8 && p.z < middle.z + 3);
  });
  EXPECT_EQ(CheckMesh(*open).holes.size(), 2U);
  const MeshPtr curved = Filled(open);
  EXPECT_LT(farthest(*curved), 0.9);  // Without curving, it is 5.
  EXPECT_NEAR(VolumeOf(*curved), VolumeOf(*ball), VolumeOf(*ball) * 0.02);
  EXPECT_LT(VolumeOf(*Filled(open, 0)), VolumeOf(*ball) * 0.9);
}

TEST_F(CurvedFillingTest, AFlatSurfaceStaysFlat) {
  // A plate whose top has uneven squares, with some of them missing.
  constexpr int kCount = 9;
  Shape plate;
  const auto number = [](int x, int y) { return static_cast<std::uint32_t>(y * (kCount + 1) + x); };
  for (int y = 0; y <= kCount; ++y) {
    for (int x = 0; x <= kCount; ++x) {
      plate.vertices.push_back({static_cast<float>(x * x), static_cast<float>(6 * y), 5});
    }
  }
  for (int y = 0; y < kCount; ++y) {
    for (int x = 0; x < kCount; ++x) {
      if (x < 3 || x > 6 || y < 3 || y > 5) {
        plate.triangles.push_back({number(x, y), number(x + 1, y), number(x + 1, y + 1)});
        plate.triangles.push_back({number(x, y), number(x + 1, y + 1), number(x, y + 1)});
      }
    }
  }
  const MeshPtr mesh = plate.ToMesh();
  const OperationSettings settings = {{"is_curved", 1}, {"largest", 120}};
  const RepairScript script = {{"fill_holes", settings}};
  RepairProgress progress;
  MemoryBudget memory;
  const auto result = RepairMesh({.mesh = mesh, .script = &script}, progress, memory);
  const RepairOutcome& outcome = std::get<RepairOutcome>(result);
  EXPECT_EQ(outcome.after.holes.size(), 1U);  // Its border is longer than that.
  EXPECT_GT(outcome.mesh->vertices().size(), mesh->vertices().size());
  double area = 0;
  for (const Triangle& t : outcome.mesh->triangles()) {
    const Vec3d a = ToDouble(outcome.mesh->vertices()[t[0]]);
    const Vec3d normal = Cross(ToDouble(outcome.mesh->vertices()[t[1]]) - a,
                               ToDouble(outcome.mesh->vertices()[t[2]]) - a);
    EXPECT_GT(normal.z, 0);
    area += normal.z / 2;
  }
  EXPECT_NEAR(area, 81 * 54, 0.02);
  for (const Vec3f& vertex : outcome.mesh->vertices()) {
    EXPECT_NEAR(vertex.z, 5, 1e-4);
  }
}

TEST_F(CurvedFillingTest, ClosesAnOpenBoxAndManyCorners) {
  Shape box = BoxShape({0, 0, 0}, {10, 10, 10});
  box.triangles.erase(box.triangles.begin() + 2, box.triangles.begin() + 4);
  EXPECT_NEAR(VolumeOf(*Filled(box.ToMesh())), 1000, 300);

  // As many corners as a scan has.
  const MeshPtr ball = MakeSphere(10, 300, 60);
  const double top = ball->bounds().center().z + 8;
  const MeshPtr filled = Filled(Without(*ball, [&](const Vec3d& p) { return p.z > top; }));
  EXPECT_LT(filled->bounds().maximum.z, ball->bounds().maximum.z + 0.5);
  EXPECT_GT(filled->bounds().maximum.z, ball->bounds().maximum.z - 0.5);
}

}  // namespace
}  // namespace mulciber
