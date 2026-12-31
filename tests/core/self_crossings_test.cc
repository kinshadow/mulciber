// Shells that cross themselves become one outer surface (AR7).
#include <gtest/gtest.h>

#include <cmath>
#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
#include "core/mesh_ops/runner/repair.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

constexpr double kPi = 3.14159265358979;

Shape ToShape(const Mesh& mesh) {
  Shape result;
  result.vertices.assign(mesh.vertices().begin(), mesh.vertices().end());
  result.triangles.assign(mesh.triangles().begin(), mesh.triangles().end());
  return result;
}

// A round bar along a path that comes back through itself.
Shape CrossingLoop(double radius) {
  constexpr std::uint32_t kSteps = 60;
  constexpr std::uint32_t kSides = 16;
  const auto path = [](double part) {
    const double angle = (1.6 * part - 0.25) * kPi;
    return Vec3d{40 * std::sin(angle), 40 * std::sin(2 * angle), 3 * std::sin(3 * angle)};
  };
  Shape result;
  for (std::uint32_t i = 0; i <= kSteps; ++i) {
    const double part = static_cast<double>(i) / kSteps;
    const Vec3d along = Normalized(path(part + 1e-5) - path(part - 1e-5));
    const Vec3d side = Normalized(Cross(along, {0.1, 0.2, 1}));
    const Vec3d up = Cross(along, side);
    for (std::uint32_t k = 0; k < kSides; ++k) {
      const double angle = 2 * kPi * k / kSides;
      result.vertices.push_back(ToFloat(path(part) + side * (radius * std::cos(angle)) +
                                        up * (radius * std::sin(angle))));
    }
  }
  for (std::uint32_t i = 0; i < kSteps; ++i) {
    for (std::uint32_t k = 0; k < kSides; ++k) {
      const std::uint32_t a = i * kSides + k;
      const std::uint32_t b = i * kSides + (k + 1) % kSides;
      result.triangles.push_back({a, b, b + kSides});
      result.triangles.push_back({a, b + kSides, a + kSides});
    }
  }
  for (std::uint32_t k = 1; k + 1 < kSides; ++k) {
    const std::uint32_t last = kSteps * kSides;
    result.triangles.push_back({0, k + 1, k});
    result.triangles.push_back({last, last + k, last + k + 1});
  }
  if (VolumeOf(*result.ToMesh()) < 0) {
    result.TurnOver();
  }
  return result;
}

// A ball that is pushed through its own bottom.
Shape DeepDent() {
  Shape result = ToShape(*MakeSphere(20, 48, 25));
  const Vec3d middle = result.ToMesh()->bounds().center();
  for (Vec3f& vertex : result.vertices) {
    const Vec3d p = ToDouble(vertex) - middle;
    if (p.z > 0) {
      vertex.z -= static_cast<float>(50 * std::exp(-(p.x * p.x + p.y * p.y) / 20));
    }
  }
  return result;
}

class SelfCrossingsTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("resolve_intersections") == nullptr) {
      GTEST_SKIP() << "resolve_intersections isn't in this build";
    }
  }

  static RepairOutcome Resolved(const MeshPtr& mesh) {
    const RepairScript script = {{"resolve_intersections"}};
    RepairProgress progress;
    MemoryBudget memory;
    auto result = RepairMesh({.mesh = mesh, .script = &script}, progress, memory);
    EXPECT_TRUE(std::holds_alternative<RepairOutcome>(result));
    EXPECT_EQ(memory.used(), 0U);
    return std::get<RepairOutcome>(result);
  }

  static std::size_t CrossingsOf(const Mesh& mesh) { return FindCrossings(mesh)->lines.size(); }
};

TEST_F(SelfCrossingsTest, ABarThroughItselfCountsOnlyOnceWhereItCrosses) {
  const MeshPtr mesh = CrossingLoop(6).ToMesh();
  ASSERT_GT(CrossingsOf(*mesh), 0U);
  const RepairOutcome outcome = Resolved(mesh);
  EXPECT_TRUE(outcome.after.is_solid());
  EXPECT_EQ(CrossingsOf(*outcome.mesh), 0U);
  // Two round bars that cross at right angles share 16/3 r³. These are flatter and lean.
  const double shared = VolumeOf(*mesh) - VolumeOf(*outcome.mesh);
  EXPECT_GT(shared, 0.7 * 16 / 3 * 216);
  EXPECT_LT(shared, 2.5 * 16 / 3 * 216);
}

TEST_F(SelfCrossingsTest, ADentThroughTheOtherSideIsCutOff) {
  const MeshPtr mesh = DeepDent().ToMesh();
  ASSERT_GT(CrossingsOf(*mesh), 0U);
  const RepairOutcome outcome = Resolved(mesh);
  EXPECT_TRUE(outcome.after.is_solid());
  EXPECT_EQ(CrossingsOf(*outcome.mesh), 0U);
  // What comes out at the bottom is seen from its back, so it isn't solid.
  EXPECT_GT(VolumeOf(*outcome.mesh), VolumeOf(*mesh));
}

TEST_F(SelfCrossingsTest, AShellThatIsInsideOutStaysSo) {
  Shape loop = CrossingLoop(6);
  const double volume = VolumeOf(*Resolved(loop.ToMesh()).mesh);
  loop.TurnOver();
  EXPECT_NEAR(VolumeOf(*Resolved(loop.ToMesh()).mesh), -volume, 1e-3 * volume);
}

TEST_F(SelfCrossingsTest, WhatIsFarFromACrossingStaysAsItIs) {
  const MeshPtr mesh = CrossingLoop(6).ToMesh();
  const RepairOutcome outcome = Resolved(mesh);
  std::size_t unchanged = 0;
  for (std::size_t i = 0; i < outcome.sources.size(); ++i) {
    const TriangleSource& source = outcome.sources[i];
    ASSERT_NE(source.triangle, TriangleSource::kNew);  // So it keeps its color.
    unchanged += source.is_changed ? 0 : 1;
  }
  EXPECT_GT(unchanged, mesh->triangles().size() / 2);
}

TEST_F(SelfCrossingsTest, CrumpledBallsBecomeSolid) {
  for (const int kind : {1, 2, 3}) {
    Shape shape = ToShape(*MakeSphere(20, 48, 25));
    for (Vec3f& vertex : shape.vertices) {
      const Vec3d p = ToDouble(vertex);
      const double bend = 0.2 + 0.05 * kind;
      const double height = 3 + kind;
      vertex = ToFloat(p + Vec3d{std::sin(1.3 * bend * p.y + kind), std::sin(bend * p.z + 2 * kind),
                                 std::sin(1.7 * bend * p.x + 3 * kind)} *
                               height);
    }
    const MeshPtr mesh = shape.ToMesh();
    const RepairOutcome outcome = Resolved(mesh);
    EXPECT_TRUE(outcome.after.is_solid()) << kind;
    EXPECT_LE(CrossingsOf(*outcome.mesh), 3U) << kind;
  }
}

TEST_F(SelfCrossingsTest, GivesUpOnASurfaceInManyLayers) {
  // A ring that goes around 40 times nearly in the same place, with each wall crossing all others
  // all the time. A real file had 90 crossings for each triangle, and filled the memory.
  constexpr std::uint32_t kSteps = 40 * 60 + 1;
  constexpr std::uint32_t kSides = 8;
  Shape shape;
  for (std::uint32_t i = 0; i < kSteps; ++i) {
    const double around = 2 * kPi * 40 * i / kSteps;
    for (std::uint32_t k = 0; k < kSides; ++k) {
      const double angle = 2 * kPi * k / kSides;
      const double radius = 5 + 0.3 * std::sin(1.7 * i + 2.9 * k);
      const double out = 30 + radius * std::cos(angle);
      shape.vertices.push_back(
          ToFloat({out * std::cos(around), out * std::sin(around), radius * std::sin(angle)}));
      const std::uint32_t next = (i + 1) % kSteps;
      const std::uint32_t a = i * kSides + k;
      const std::uint32_t b = i * kSides + (k + 1) % kSides;
      const std::uint32_t c = next * kSides + (k + 1) % kSides;
      const std::uint32_t d = next * kSides + k;
      shape.triangles.push_back({a, d, c});
      shape.triangles.push_back({a, c, b});
    }
  }
  const MeshPtr mesh = shape.ToMesh();
  ASSERT_TRUE(CheckMesh(*mesh).is_solid());
  EXPECT_EQ(Resolved(mesh).mesh, mesh);
}

}  // namespace
}  // namespace mulciber
