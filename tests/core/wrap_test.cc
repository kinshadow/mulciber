// A new closed surface around everything (AR9).
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>
#include <span>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/crossings.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/geometry/surface_finder.h"
#include "core/mesh_ops/api/mesh_operation.h"
#include "core/mesh_ops/runner/operations.h"
#include "core/mesh_ops/runner/repair.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

class PlainContext : public OperationContext {
 public:
  using OperationContext::OperationContext;
  bool is_canceled() const override { return false; }
  void ReportProgress(double /*fraction*/) override {}
  void ReportArea(std::span<const std::uint32_t> /*triangles*/) override {}
  void SetLibraryWork(const LibraryWork* /*work*/) override {}
};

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

// A step whose edges run along no axis if it is turned.
Shape TurnedStep(const std::function<Vec3d(const Vec3d&)>& turned) {
  const std::vector<Vec3d> outline = {{0, 0, 0},   {30, 0, 0},  {30, 10, 0},
                                      {12, 10, 0}, {12, 25, 0}, {0, 25, 0}};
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
  return step;
}

// Such edges once got a ragged bevel. Where the skin folded over itself, a place can stay a bit
// blunt. Which ones depends on the last digit, so on the processor as well.
TEST_F(WrapTest, ReachesIntoInwardEdges) {
  constexpr double kPrecision = 1;
  int places = 0;
  int blunt = 0;
  for (const double angle : {0.264, 0.334, 0.37, 0.406, 0.507}) {
    const auto turned = [angle](const Vec3d& p) {
      const double c = std::cos(angle);
      const double s = std::sin(angle);
      const Vec3d q{p.x * c - p.y * s, p.x * s + p.y * c, p.z};
      return Vec3d{q.x * c - q.z * s, q.y, q.x * s + q.z * c};
    };
    const Shape step = TurnedStep(turned);
    ASSERT_TRUE(CheckMesh(*step.ToMesh()).is_solid());
    const MeshPtr wrapped = Wrapped(step, kPrecision);
    const SurfaceFinder finder(*wrapped);
    for (int z = 1; z < 30; ++z) {
      const double distance = finder.NearestTo(turned({12, 10, static_cast<double>(z)})).distance;
      EXPECT_LT(distance, 0.6 * kPrecision) << angle << ' ' << z;
      ++places;
      blunt += distance > 0.1 * kPrecision ? 1 : 0;
    }
  }
  EXPECT_LE(blunt, places * 3 / 100);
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

// Only for the triangles that `is_selected` says yes to, by their middle.
class RebuildAreaTest : public WrapTest {
 protected:
  static std::vector<std::uint32_t> Chosen(const Mesh& mesh,
                                           const std::function<bool(const Vec3d&)>& is_selected) {
    std::vector<std::uint32_t> result;
    for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
      Vec3d middle;
      for (const std::uint32_t corner : mesh.triangles()[i]) {
        middle = middle + ToDouble(mesh.vertices()[corner]) * (1.0 / 3);
      }
      if (is_selected(middle)) {
        result.push_back(i);
      }
    }
    return result;
  }

  static std::variant<OperationResult, OperationError> Run(const Mesh& mesh,
                                                           std::vector<std::uint32_t> triangles,
                                                           const OperationSettings& settings) {
    MemoryBudget memory;
    PlainContext context(memory);
    return FindOperation("wrap")->Run(mesh, {.triangles = std::move(triangles)}, settings, context);
  }

  // Closed, without crossings, and the rest is as it was.
  static OperationResult Rebuilt(const Mesh& mesh, const std::vector<std::uint32_t>& triangles,
                                 double precision, double gap = 0) {
    auto run = Run(mesh, triangles, {{"precision", precision}, {"gap", gap}});
    if (!std::holds_alternative<OperationResult>(run)) {
      ADD_FAILURE() << "couldn't be rebuilt";
      return {};
    }
    OperationResult result = std::get<OperationResult>(std::move(run));
    EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
    EXPECT_TRUE(FindCrossings(*result.mesh)->lines.empty());
    std::vector<std::uint8_t> is_selected(mesh.triangles().size());
    for (const std::uint32_t triangle : triangles) {
      is_selected[triangle] = 1;
    }
    std::size_t kept = 0;
    for (std::size_t i = 0; i < result.sources.size(); ++i) {
      const auto& [triangle, is_changed] = result.sources[i];
      if (is_changed) {
        continue;
      }
      EXPECT_EQ(is_selected[triangle], 0);
      ++kept;
      for (std::size_t k = 0; k < 3; ++k) {
        EXPECT_EQ(result.mesh->vertices()[result.mesh->triangles()[i].at(k)],
                  mesh.vertices()[mesh.triangles()[triangle].at(k)]);
      }
    }
    // Some beside a crooked outline may go along.
    EXPECT_GE(static_cast<double>(kept),
              0.98 * static_cast<double>(mesh.triangles().size() - triangles.size()));
    EXPECT_EQ(result.selected.triangles.size(), result.sources.size() - kept);
    return result;
  }
};

TEST_F(RebuildAreaTest, TheRestStaysAsItIs) {
  const MeshPtr ball = MakeSphere(20, 90, 45);
  const std::vector<std::uint32_t> top = Chosen(*ball, [](const Vec3d& p) { return p.z > 32; });
  const std::vector<std::uint32_t> belt =
      Chosen(*ball, [](const Vec3d& p) { return p.z > 12 && p.z < 28; });
  for (const std::vector<std::uint32_t>& area : {top, belt}) {
    const OperationResult result = Rebuilt(*ball, area, 0.8);
    ASSERT_TRUE(result.mesh);
    EXPECT_NEAR(VolumeOf(*result.mesh), VolumeOf(*ball), VolumeOf(*ball) * 0.003);
    EXPECT_LT(result.largest_move_mm, 0.2);
  }
}

TEST_F(RebuildAreaTest, EdgesInTheAreaStaySharp) {
  const MeshPtr box = BoxShape({0, 0, 0}, {30, 20, 10}).ToMesh();
  // The top and one side.
  const OperationResult result = Rebuilt(*box, {2, 3, 4, 5}, 0.5);
  ASSERT_TRUE(result.mesh);
  EXPECT_NEAR(VolumeOf(*result.mesh), 6000, 6);
  EXPECT_LT(Farthest(*box, *result.mesh), 0.1);
}

TEST_F(RebuildAreaTest, FaultsInTheAreaAreGone) {
  // A bar in the top of a box, which is left open, and doubled triangles.
  Shape shape = BoxShape({0, 0, 0}, {30, 20, 10});
  const Shape bar = BoxShape({10, 5, 5}, {20, 15, 15});
  const auto count = static_cast<std::uint32_t>(shape.vertices.size());
  shape.vertices.insert(shape.vertices.end(), bar.vertices.begin(), bar.vertices.end());
  for (const Triangle& t : bar.triangles) {
    shape.triangles.push_back({t[0] + count, t[1] + count, t[2] + count});
  }
  shape.triangles.push_back(shape.triangles[2]);
  shape.triangles.push_back(shape.triangles[14]);
  const MeshPtr mesh = shape.ToMesh();
  std::vector<std::uint32_t> area = {2, 3};
  for (std::uint32_t i = 12; i < mesh->triangles().size(); ++i) {
    area.push_back(i);
  }
  const OperationResult result = Rebuilt(*mesh, area, 0.5);
  ASSERT_TRUE(result.mesh);
  EXPECT_NEAR(VolumeOf(*result.mesh), 6500, 20);
}

TEST_F(RebuildAreaTest, AThinWallKeepsItsOtherSide) {
  const MeshPtr wall = BoxShape({0, 0, 0}, {30, 20, 0.6F}).ToMesh();
  const OperationResult result = Rebuilt(*wall, {2, 3}, 1);
  ASSERT_TRUE(result.mesh);
  EXPECT_NEAR(VolumeOf(*result.mesh), 360, 10);
}

TEST_F(RebuildAreaTest, SaysIfItCannotBeJoined) {
  const MeshPtr box = BoxShape({0, 0, 0}, {30, 20, 10}).ToMesh();
  const auto run = Run(*box, {2}, {{"precision", 60}});
  ASSERT_TRUE(std::holds_alternative<OperationError>(run));
  EXPECT_EQ(std::get<OperationError>(run).kind, OperationError::Kind::kFailed);
}

// An area that ends at an open edge, and one from which the skin gets in through a hole.
TEST_F(RebuildAreaTest, SaysWhereItCannotBeJoined) {
  const MeshPtr ball = MakeSphere(20, 90, 45);
  const auto without = [&](const std::function<bool(const Vec3d&)>& is_left_out) {
    std::vector<Triangle> triangles;
    const std::vector<std::uint32_t> out = Chosen(*ball, is_left_out);
    for (std::uint32_t i = 0; i < ball->triangles().size(); ++i) {
      if (!std::ranges::binary_search(out, i)) {
        triangles.push_back(ball->triangles()[i]);
      }
    }
    return std::get<MeshPtr>(
        Mesh::Create({ball->vertices().begin(), ball->vertices().end()}, std::move(triangles)));
  };
  const Vec3d hole{20, 0, 20};
  const auto is_hole = [&hole](const Vec3d& p) { return Length(p - hole) < 6; };
  const MeshPtr open = without(is_hole);
  const std::vector<std::uint32_t> beside =
      Chosen(*open, [](const Vec3d& p) { return p.x > 12 && p.y > 0; });
  const std::vector<std::uint32_t> around =
      Chosen(*open, [&hole](const Vec3d& p) { return Length(p - hole) < 11; });
  for (const std::vector<std::uint32_t>& area : {beside, around}) {
    const auto run = Run(*open, area, {{"precision", 0.8}});
    ASSERT_TRUE(std::holds_alternative<OperationError>(run));
    const OperationError& error = std::get<OperationError>(run);
    EXPECT_EQ(error.kind, OperationError::Kind::kFailed);
    ASSERT_FALSE(error.where.empty());
    EXPECT_LT(error.where.size(), open->triangles().size() / 10);
    for (const std::uint32_t triangle : error.where) {
      ASSERT_LT(triangle, open->triangles().size());
      const Vec3d corner = ToDouble(open->vertices()[open->triangles()[triangle][0]]);
      EXPECT_LT(Length(corner - hole), 14);
    }
  }
}

}  // namespace
}  // namespace mulciber
