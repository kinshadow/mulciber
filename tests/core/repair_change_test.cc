#include "core/mesh_ops/runner/repair_change.h"

#include <gtest/gtest.h>

#include <variant>

#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

// Every triangle of `after` is new, unless `kept` of them are the first ones of the original.
RepairOutcome OutcomeOf(const MeshPtr& after, std::uint32_t kept = 0) {
  RepairOutcome result{.mesh = after, .sources = {}, .steps = {}, .before = {}, .after = {}};
  result.sources.resize(after->triangles().size());
  for (std::uint32_t i = 0; i < kept; ++i) {
    result.sources[i] = {.triangle = i, .is_changed = false};
  }
  return result;
}

constexpr double kTolerance = 1e-5;

TEST(RepairChangeTest, NothingChangedIsZero) {
  const MeshPtr box = MakeBox({10, 10, 10});
  RepairOutcome outcome = OutcomeOf(box);
  outcome.sources.clear();
  const auto change = MeasureChange(*box, outcome, {});
  ASSERT_TRUE(change);
  EXPECT_EQ(change->largest_mm, 0);
  EXPECT_TRUE(change->gone.empty());
}

TEST(RepairChangeTest, OtherTrianglesInTheSamePlaceAreNoChange) {
  // Finer, but the same shape.
  Shape fine = BoxShape({0, 0, 0}, {10, 10, 10});
  const MeshPtr before = fine.ToMesh();
  fine.vertices.push_back({5, 5, 0});
  fine.triangles.erase(fine.triangles.begin(), fine.triangles.begin() + 2);
  for (const auto& [a, b] : {std::pair{0U, 2U}, {2U, 3U}, {3U, 1U}, {1U, 0U}}) {
    fine.triangles.push_back({a, b, 8});
  }
  const auto change = MeasureChange(*before, OutcomeOf(fine.ToMesh()), {});
  ASSERT_TRUE(change);
  EXPECT_NEAR(change->largest_mm, 0, kTolerance);
  EXPECT_TRUE(change->gone.empty());
}

TEST(RepairChangeTest, FindsWhatWasAddedAndWhatIsGone) {
  Shape small = BoxShape({0, 0, 0}, {10, 10, 10});
  Shape both = small;
  both.Add(BoxShape({30, 0, 0}, {32, 2, 2}));
  const MeshPtr one = small.ToMesh();
  const MeshPtr two = both.ToMesh();

  const auto added = MeasureChange(*one, OutcomeOf(two, 12), {});
  ASSERT_TRUE(added);
  EXPECT_NEAR(added->largest_mm, 22, kTolerance);
  EXPECT_NEAR(added->place[0].x, 32, kTolerance);
  EXPECT_NEAR(added->place[1].x, 10, kTolerance);
  EXPECT_TRUE(added->gone.empty());

  const auto removed = MeasureChange(*two, OutcomeOf(one, 12), {});
  ASSERT_TRUE(removed);
  EXPECT_NEAR(removed->largest_mm, 22, kTolerance);
  EXPECT_EQ(removed->gone.size(), 12U);
  EXPECT_EQ(removed->gone.front(), 12U);
}

TEST(RepairChangeTest, SeesAChangeInTheMiddleOfATriangle) {
  // A wall that was between two corners of large triangles.
  Shape bent = BoxShape({0, 0, 0}, {10, 10, 10});
  const MeshPtr before = bent.ToMesh();
  bent.vertices.push_back({5, 5, 7});
  bent.triangles.erase(bent.triangles.begin() + 2, bent.triangles.begin() + 4);
  for (const auto& [a, b] : {std::pair{4U, 5U}, {5U, 7U}, {7U, 6U}, {6U, 4U}}) {
    bent.triangles.push_back({a, b, 8});
  }
  const auto change = MeasureChange(*before, OutcomeOf(bent.ToMesh()), {});
  ASSERT_TRUE(change);
  EXPECT_NEAR(change->largest_mm, 3, 0.05);
  EXPECT_EQ(change->gone.size(), 2U);
}

TEST(RepairChangeTest, WallsThatWereInsideDoNotCount) {
  Shape shape = BoxShape({0, 0, 0}, {20, 20, 20});
  const MeshPtr solid = shape.ToMesh();
  shape.Add(BoxShape({8, 8, 8}, {12, 12, 12}));
  RepairOutcome outcome = OutcomeOf(solid, 12);
  outcome.after = CheckMesh(*solid);
  const auto change = MeasureChange(*shape.ToMesh(), outcome, {});
  ASSERT_TRUE(change);
  EXPECT_EQ(change->largest_mm, 0);
  EXPECT_TRUE(change->gone.empty());
}

TEST(RepairChangeTest, CanBeStopped) {
  const MeshPtr ball = MakeSphere(10, 40, 20);
  EXPECT_FALSE(MeasureChange(*ball, OutcomeOf(ball), [] { return true; }));
}

TEST(RepairChangeTest, FollowsARealRepair) {
  if (FindOperation("fill_holes") == nullptr) {
    GTEST_SKIP() << "fill_holes isn't in this build";
  }
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.erase(shape.triangles.begin() + 2, shape.triangles.begin() + 4);
  const MeshPtr mesh = shape.ToMesh();
  RepairProgress progress;
  MemoryBudget memory;
  const RepairScript script = {{"fill_holes"}};
  const auto result = RepairMesh({.mesh = mesh, .script = &script}, progress, memory);
  const auto change = MeasureChange(*mesh, std::get<RepairOutcome>(result), {});
  ASSERT_TRUE(change);
  // The middle of the new top is this far from its sides.
  EXPECT_NEAR(change->largest_mm, 5, 0.05);
  EXPECT_TRUE(change->gone.empty());
}

}  // namespace
}  // namespace mulciber
