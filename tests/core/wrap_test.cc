// A new closed surface around everything (AR9).
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <variant>
#include <vector>

#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/geometry/surface_finder.h"
#include "core/mesh_ops/runner/operations.h"
#include "core/mesh_ops/runner/repair.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

class WrapTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("wrap") == nullptr) {
      GTEST_SKIP() << "wrap isn't in this build";
    }
  }

  // Always solid, and never crosses itself.
  static MeshPtr Wrapped(const Shape& shape, double precision, double gap = 0) {
    const RepairScript script = {{"wrap", {{"precision", precision}, {"gap", gap}}}};
    RepairProgress progress;
    MemoryBudget memory;
    auto result = RepairMesh({.mesh = shape.ToMesh(), .script = &script}, progress, memory);
    EXPECT_TRUE(std::holds_alternative<RepairOutcome>(result));
    EXPECT_EQ(memory.used(), 0U);
    const auto& outcome = std::get<RepairOutcome>(result);
    EXPECT_TRUE(outcome.after.is_solid());
    EXPECT_FALSE(outcome.after.is_inside_out);
    EXPECT_TRUE(FindCrossings(*outcome.mesh)->lines.empty()) << precision << ' ' << gap;
    return outcome.mesh;
  }

  // How far the corners of one are from the surface of the other, at most.
  static double Farthest(const Mesh& from, const Mesh& to) {
    const SurfaceFinder finder(to);
    double result = 0;
    for (const Vec3f& vertex : from.vertices()) {
      result = std::max(result, finder.NearestTo(ToDouble(vertex)).distance);
    }
    return result;
  }
};

TEST_F(WrapTest, StaysWithinThePrecision) {
  const Shape box = BoxShape({0, 0, 0}, {30, 20, 10});
  for (const double precision : {3.0, 1.0}) {
    const MeshPtr wrapped = Wrapped(box, precision);
    EXPECT_LT(Farthest(*wrapped, *box.ToMesh()), precision);
    EXPECT_LT(Farthest(*box.ToMesh(), *wrapped), precision);
    EXPECT_NEAR(VolumeOf(*wrapped), 6000, 6000 * 0.02 * precision);
  }
}

TEST_F(WrapTest, ReachesIntoInwardEdges) {
  // A step, turned so that nothing lines up with the grid. Such edges once got a ragged bevel.
  const std::vector<Vec3d> outline = {{0, 0, 0},   {30, 0, 0},  {30, 10, 0},
                                      {12, 10, 0}, {12, 25, 0}, {0, 25, 0}};
  const auto turned = [](const Vec3d& p) {
    const double c = std::cos(0.37);
    const double s = std::sin(0.37);
    const Vec3d q{p.x * c - p.y * s, p.x * s + p.y * c, p.z};
    return Vec3d{q.x * c - q.z * s, q.y, q.x * s + q.z * c};
  };
  Shape step;
  for (const double z : {0.0, 30.0}) {
    for (const Vec3d& p : outline) {
      step.vertices.push_back(ToFloat(turned({p.x, p.y, z})));
    }
  }
  for (std::uint32_t i = 0; i < 6; ++i) {
    const std::uint32_t next = (i + 1) % 6;
    step.triangles.push_back({i, next, next + 6});
    step.triangles.push_back({i, next + 6, i + 6});
  }
  for (const Triangle& t : std::vector<Triangle>{{0, 1, 2}, {0, 2, 3}, {0, 3, 4}, {0, 4, 5}}) {
    step.triangles.push_back({t[0], t[2], t[1]});
    step.triangles.push_back({t[0] + 6, t[1] + 6, t[2] + 6});
  }
  ASSERT_TRUE(CheckMesh(*step.ToMesh()).is_solid());
  constexpr double kPrecision = 1;
  const MeshPtr wrapped = Wrapped(step, kPrecision);
  const SurfaceFinder finder(*wrapped);
  for (int z = 1; z < 30; ++z) {
    const Vec3d place = turned({12, 10, static_cast<double>(z)});
    EXPECT_LT(finder.NearestTo(place).distance, 0.1 * kPrecision) << z;
  }
}

TEST_F(WrapTest, FinerPrecisionIsExpectedToTakeMoreMemory) {
  const MeshPtr box = BoxShape({0, 0, 0}, {30, 20, 10}).ToMesh();
  const MeshOperation& wrap = *FindOperation("wrap");
  EXPECT_GT(wrap.EstimateMemory(*box, {{"precision", 0.5}}),
            3 * wrap.EstimateMemory(*box, {{"precision", 1.0}}));
}

TEST_F(WrapTest, WrapsWhatIsBadlyBroken) {
  // Triangles that are turned over, missing, double and apart, with another box in between.
  Shape broken = BoxShape({0, 0, 0}, {20, 20, 20});
  broken.Add(BoxShape({10, 10, 10}, {30, 30, 30}));
  std::swap(broken.triangles[4][0], broken.triangles[4][1]);
  std::swap(broken.triangles[20][0], broken.triangles[20][1]);
  broken.triangles.push_back(broken.triangles[9]);
  broken = TakenApart(broken);
  EXPECT_NEAR(VolumeOf(*Wrapped(broken, 1)), 15'000, 300);
}

TEST_F(WrapTest, ClosesGapsUpToAWidth) {
  Shape box = BoxShape({0, 0, 0}, {20, 20, 20});
  // A slot in the top that is 2 mm wide.
  box.triangles.erase(box.triangles.begin() + 2, box.triangles.begin() + 4);
  for (const float x : {0.0F, 11.0F}) {
    Shape half;
    half.vertices = {{x, 0, 20}, {x + 9, 0, 20}, {x + 9, 20, 20}, {x, 20, 20}};
    half.triangles = {{0, 1, 2}, {0, 2, 3}};
    box.Add(half);
  }
  EXPECT_NEAR(VolumeOf(*Wrapped(box, 1, 3)), 8000, 250);
  // Otherwise it is a box with a thin wall.
  EXPECT_LT(VolumeOf(*Wrapped(box, 1)), 4000);
}

TEST_F(WrapTest, ClosingGapsWorksForAnyWidth) {
  Shape boxes = BoxShape({0, 0, 0}, {20, 20, 20});
  boxes.Add(BoxShape({10, 10, 10}, {30, 30, 30}));
  for (const double gap : {1.5, 2.1, 3.0, 5.0, 8.0}) {
    // The inner corners fill up with the width, but nothing else does.
    const double volume = VolumeOf(*Wrapped(boxes, 2, gap));
    EXPECT_GT(volume, 15'000) << gap;
    EXPECT_LT(volume, 15'700) << gap;
  }
}

TEST_F(WrapTest, KeepsASpaceInsideButNotWhatIsInsideOfASolid) {
  Shape hollow = BoxShape({0, 0, 0}, {30, 20, 10});
  Shape filled = hollow;
  Shape inside = BoxShape({5, 5, 3}, {25, 15, 7});
  filled.Add(inside);
  EXPECT_NEAR(VolumeOf(*Wrapped(filled, 1)), 6000, 90);
  inside.TurnOver();
  hollow.Add(inside);
  EXPECT_NEAR(VolumeOf(*Wrapped(hollow, 1)), 5200, 90);
  hollow.TurnOver();
  EXPECT_NEAR(VolumeOf(*Wrapped(hollow, 1)), 5200, 90);
}

TEST_F(WrapTest, ASheetGetsAThickness) {
  Shape sheet;
  sheet.vertices = {{0, 0, 0}, {20, 0, 0}, {20, 20, 0}, {0, 20, 0}};
  sheet.triangles = {{0, 1, 2}, {0, 2, 3}};
  const MeshPtr wrapped = Wrapped(sheet, 1);
  // It is as thick as the precision.
  EXPECT_NEAR(wrapped->bounds().maximum.z - wrapped->bounds().minimum.z, 1, 0.1);
  EXPECT_NEAR(VolumeOf(*wrapped), 400, 80);
}

}  // namespace
}  // namespace mulciber
