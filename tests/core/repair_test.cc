#include "core/mesh_ops/runner/repair.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <map>
#include <string>
#include <thread>

#include "core/geometry/crossings.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

RepairOutcome Repaired(const MeshPtr& mesh, const RepairScript& script = StandardRepair()) {
  RepairProgress progress;
  MemoryBudget memory;
  auto result = RepairMesh({.mesh = mesh, .script = &script}, progress, memory);
  if (const auto* error = std::get_if<RepairError>(&result)) {
    ADD_FAILURE() << "failed in " << error->operation << ", " << static_cast<int>(error->kind);
    return {.mesh = mesh, .sources = {}, .steps = {}, .before = {}, .after = {}};
  }
  EXPECT_EQ(memory.used(), 0U);
  auto& outcome = std::get<RepairOutcome>(result);
  if (outcome.mesh != mesh) {
    EXPECT_EQ(outcome.sources.size(), outcome.mesh->triangles().size());
  }
  return outcome;
}

std::map<std::string, std::size_t> FixedBy(const RepairOutcome& outcome) {
  std::map<std::string, std::size_t> result;
  for (const RepairOutcome::Step& step : outcome.steps) {
    result[std::string(step.operation->id)] += step.fixed;
  }
  return result;
}

using Counts = std::map<std::string, std::size_t>;

constexpr double kTolerance = 1e-3;

// Needs all operations, and the app can be built without some (MO3).
class RepairTest : public testing::Test {
 protected:
  void SetUp() override {
    for (const RepairStep& step : StandardRepair()) {
      if (FindOperation(step.operation) == nullptr) {
        GTEST_SKIP() << step.operation << " isn't in this build";
      }
    }
  }
};

TEST_F(RepairTest, LeavesGoodMeshesAlone) {
  Shape two = BoxShape({0, 0, 0}, {10, 10, 10});
  two.Add(BoxShape({20, 0, 0}, {30, 10, 10}));
  for (const Shape& shape :
       {BoxShape({0, 0, 0}, {10, 10, 10}), two, TakenApart(BoxShape({0, 0, 0}, {10, 10, 10}))}) {
    const MeshPtr mesh = shape.ToMesh();
    EXPECT_EQ(Repaired(mesh).mesh, mesh);
  }
}

TEST_F(RepairTest, FillsMissingTriangles) {
  Shape shape = BoxShape({0, 0, 0}, {10, 20, 30});
  shape.triangles.erase(shape.triangles.begin() + 2, shape.triangles.begin() + 4);
  for (const Shape& broken : {shape, TakenApart(shape)}) {
    const RepairOutcome outcome = Repaired(broken.ToMesh());
    EXPECT_EQ(FixedBy(outcome), (Counts{{"fill_holes", 1}}));
    EXPECT_EQ(outcome.before.holes.size(), 1U);
    EXPECT_TRUE(outcome.after.is_solid());
    EXPECT_EQ(outcome.mesh->triangles().size(), 12U);
    EXPECT_NEAR(VolumeOf(*outcome.mesh), 6000, kTolerance);
    EXPECT_EQ(std::ranges::count(outcome.sources, TriangleSource{}), 2);
  }
}

TEST_F(RepairTest, ClosesTheEndOfATubeAndKeepsItsHole) {
  const auto tube = MakePrimitive(DefaultPrimitive(PrimitiveShape::kTube));
  const double volume = VolumeOf(*tube);
  Shape open;
  open.vertices.assign(tube->vertices().begin(), tube->vertices().end());
  for (const Triangle& t : tube->triangles()) {
    const float top = static_cast<float>(tube->bounds().maximum.z);
    if (std::ranges::any_of(t, [&](std::uint32_t v) { return open.vertices[v].z != top; })) {
      open.triangles.push_back(t);
    }
  }
  const RepairOutcome outcome = Repaired(open.ToMesh());
  EXPECT_EQ(outcome.before.holes.size(), 2U);
  EXPECT_EQ(outcome.after.fault_count(), 0U);
  EXPECT_NEAR(VolumeOf(*outcome.mesh), volume, volume * 1e-5);
}

TEST_F(RepairTest, FillsHolesThatAreNotFlat) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  // One triangle of the top, one of the front beside it: they share the edge from 4 to 5.
  shape.triangles.erase(shape.triangles.begin() + 5);
  shape.triangles.erase(shape.triangles.begin() + 2);
  const RepairOutcome outcome = Repaired(shape.ToMesh());
  EXPECT_EQ(outcome.before.holes.size(), 1U);
  EXPECT_TRUE(outcome.after.is_solid());
  EXPECT_GT(VolumeOf(*outcome.mesh), 700);
}

TEST_F(RepairTest, StitchesGapsAndCornersThatLieOnEdges) {
  // The top is a separate square, a little away and divided differently.
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.erase(shape.triangles.begin() + 2, shape.triangles.begin() + 4);
  Shape lid;
  lid.vertices = {{0, 0, 10.004F}, {10.004F, 0, 10}, {10, 10, 10}, {0, 10, 10}, {5, 0, 10}};
  lid.triangles = {{0, 4, 3}, {4, 2, 3}, {4, 1, 2}};
  shape.Add(lid);
  const RepairOutcome outcome = Repaired(shape.ToMesh());
  EXPECT_EQ(FixedBy(outcome).count("fill_holes"), 0U);
  EXPECT_GT(FixedBy(outcome)["stitch"], 0U);
  EXPECT_EQ(outcome.after.fault_count(), 0U);
  EXPECT_NEAR(VolumeOf(*outcome.mesh), 1000, 0.5);
  EXPECT_GT(outcome.largest_move_mm, 0.003);
  EXPECT_LT(outcome.largest_move_mm, 0.01);
}

TEST_F(RepairTest, TurnsTrianglesOut) {
  Shape one_turned = BoxShape({0, 0, 0}, {10, 10, 10});
  std::swap(one_turned.triangles[7][0], one_turned.triangles[7][1]);
  const RepairOutcome one = Repaired(one_turned.ToMesh());
  EXPECT_EQ(FixedBy(one), (Counts{{"fix_facing", 1}}));
  EXPECT_EQ(one.after.fault_count(), 0U);

  Shape inside_out = BoxShape({0, 0, 0}, {10, 10, 10});
  inside_out.TurnOver();
  EXPECT_NEAR(VolumeOf(*Repaired(inside_out.ToMesh()).mesh), 1000, kTolerance);
}

TEST_F(RepairTest, CavitiesStayCavities) {
  Shape shape = BoxShape({0, 0, 0}, {30, 30, 30});
  Shape cavity = BoxShape({10, 10, 10}, {20, 20, 20});
  cavity.TurnOver();
  shape.Add(cavity);
  const MeshPtr mesh = shape.ToMesh();
  EXPECT_EQ(Repaired(mesh).mesh, mesh);

  Shape turned = shape;
  turned.TurnOver();
  EXPECT_NEAR(VolumeOf(*Repaired(turned.ToMesh()).mesh), 26000, kTolerance);

  // Also if another solid goes into it.
  shape.Add(BoxShape({-5, 14, 14}, {15, 16, 16}));
  const RepairOutcome crossed = Repaired(shape.ToMesh());
  EXPECT_NEAR(VolumeOf(*crossed.mesh), 26000 + 5 * 4 + 5 * 4, 0.01);
  EXPECT_TRUE(crossed.after.is_solid());
}

TEST_F(RepairTest, RemovesDoubleAndFlatTriangles) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.push_back(shape.triangles[6]);
  shape.triangles.push_back({1, 1, 2});
  // A corner in the middle of an edge, with a triangle without area.
  shape.vertices.push_back({5, 0, 0});
  shape.triangles[4] = {0, 8, 5};
  shape.triangles.push_back({8, 1, 5});
  shape.triangles.push_back({0, 1, 8});
  const RepairOutcome outcome = Repaired(shape.ToMesh());
  EXPECT_EQ(FixedBy(outcome), (Counts{{"remove_faulty", 3}}));
  EXPECT_EQ(outcome.after.fault_count(), 0U);
  EXPECT_NEAR(VolumeOf(*outcome.mesh), 1000, kTolerance);
}

TEST_F(RepairTest, SeparatesSolidsThatShareAnEdge) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.Add(BoxShape({10, 10, 0}, {20, 20, 10}));
  const Shape apart = TakenApart(shape);
  // As the file has it, nothing is wrong. An STL file doesn't say what belongs together.
  EXPECT_TRUE(CheckMesh(*shape.ToMesh()).is_solid());
  EXPECT_EQ(CheckMesh(*apart.ToMesh()).crowded_edges.size(), 1U);
  const RepairOutcome outcome = Repaired(apart.ToMesh());
  EXPECT_EQ(FixedBy(outcome), (Counts{{"split_shared", 1}}));
  EXPECT_EQ(outcome.after.fault_count(), 0U);
  EXPECT_EQ(outcome.mesh->vertices().size(), 16U);
  EXPECT_NEAR(VolumeOf(*outcome.mesh), 2000, kTolerance);
}

TEST_F(RepairTest, RemovesAWallInside) {
  // Two boxes side by side, with one wall between them.
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.erase(shape.triangles.begin() + 6, shape.triangles.begin() + 8);
  Shape right = BoxShape({10, 0, 0}, {25, 10, 10});
  shape.Add(right);
  const RepairOutcome outcome = Repaired(TakenApart(shape).ToMesh());
  EXPECT_EQ(FixedBy(outcome), (Counts{{"split_shared", 4}}));
  EXPECT_EQ(outcome.after.fault_count(), 0U);
  EXPECT_EQ(outcome.mesh->triangles().size(), 20U);
  EXPECT_NEAR(VolumeOf(*outcome.mesh), 2500, kTolerance);
}

TEST_F(RepairTest, MergesShellsThatCross) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.Add(BoxShape({5, 5, 5}, {15, 15, 15}));
  // Only touches nothing, so it stays as it is.
  shape.Add(BoxShape({40, 0, 0}, {50, 10, 10}));
  const RepairOutcome outcome = Repaired(shape.ToMesh());
  EXPECT_EQ(FixedBy(outcome), (Counts{{"resolve_intersections", 1}}));
  EXPECT_NEAR(VolumeOf(*outcome.mesh), 1000 + 1000 - 125 + 1000, kTolerance);
  EXPECT_TRUE(outcome.after.is_solid());
  EXPECT_TRUE(FindCrossings(*outcome.mesh)->lines.empty());
  const auto kept = std::ranges::count(outcome.sources, false, &TriangleSource::is_changed);
  EXPECT_GE(kept, 12 + 6 + 6);
  EXPECT_EQ(std::ranges::count(outcome.sources, TriangleSource::kNew, &TriangleSource::triangle),
            0);
}

TEST_F(RepairTest, RemovesSpecksWithoutMergingThem) {
  // Flat specks that cross each other and the box, as merging solids leaves them in some files.
  Shape shape = BoxShape({0, 0, 0}, {100, 100, 100});
  constexpr std::size_t kSpecks = 300;
  for (std::size_t i = 0; i < kSpecks; ++i) {
    const float place = 50 + static_cast<float>(i % 17) * 0.01F;
    const float height = 99.8F + static_cast<float>(i % 13) * 0.01F;
    shape.Add(BoxShape({place, 50, height}, {place + 0.0002F, 50.5F, height + 0.5F}));
  }
  // Small, but it could be printed. The other is thin, but not small.
  shape.Add(BoxShape({120, 0, 0}, {120.3F, 0.3F, 0.3F}));
  shape.Add(BoxShape({0, 120, 0}, {50, 170, 0.0002F}));
  const RepairOutcome outcome = Repaired(shape.ToMesh());
  EXPECT_EQ(FixedBy(outcome), (Counts{{"remove_shells", kSpecks}}));
  EXPECT_EQ(outcome.mesh->triangles().size(), 36U);
  EXPECT_EQ(outcome.after.fault_count(), 0U);
}

TEST_F(RepairTest, EndsForShellsThatLieOnEachOther) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.Add(BoxShape({0, 0, 0}, {10, 10, 10}));
  shape.Add(BoxShape({0, 0, 0}, {10, 10, 10}));
  Shape turned = shape;
  turned.TurnOver();
  for (const Shape& each : {shape, turned}) {
    const RepairOutcome outcome = Repaired(each.ToMesh());
    // All face out. They aren't made into one so far.
    EXPECT_NEAR(VolumeOf(*outcome.mesh), 3000, kTolerance);
  }
}

TEST_F(RepairTest, KeepsAModelInTheWrongUnit) {
  // A box of 5 cm in meters, beside one of 1 mm.
  Shape shape = BoxShape({0, 0, 0}, {0.05F, 0.05F, 0.05F});
  shape.Add(BoxShape({0.06F, 0, 0}, {0.061F, 0.001F, 0.001F}));
  const MeshPtr mesh = shape.ToMesh();
  EXPECT_EQ(Repaired(mesh).mesh, mesh);
}

TEST_F(RepairTest, RepairsManyFaultsAtOnce) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.erase(shape.triangles.begin() + 3);
  std::swap(shape.triangles[5][0], shape.triangles[5][1]);
  Shape other = BoxShape({5, 5, 5}, {15, 15, 15});
  other.TurnOver();
  other.triangles.push_back(other.triangles[8]);
  shape.Add(other);
  const RepairOutcome outcome = Repaired(TakenApart(shape).ToMesh());
  EXPECT_EQ(outcome.after.fault_count(), 0U);
  EXPECT_NEAR(VolumeOf(*outcome.mesh), 1875, kTolerance);
}

TEST_F(RepairTest, FillsHolesThatTouchAtACorner) {
  // Two holes in one corner of a box, on two sides that don't share an open edge.
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  std::erase(shape.triangles, Triangle{0, 2, 3});
  std::erase(shape.triangles, Triangle{0, 1, 5});
  for (const Shape& broken : {shape, TakenApart(shape)}) {
    const RepairOutcome outcome = Repaired(broken.ToMesh());
    EXPECT_TRUE(outcome.after.is_solid());
    EXPECT_NEAR(VolumeOf(*outcome.mesh), 1000, kTolerance);
  }
}

TEST_F(RepairTest, RepairsOneHoleOnly) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.erase(shape.triangles.begin() + 10);
  shape.triangles.erase(shape.triangles.begin() + 2);
  const MeshPtr mesh = shape.ToMesh();
  const MeshReport before = CheckMesh(*mesh);
  ASSERT_EQ(before.holes.size(), 2U);
  RepairProgress progress;
  MemoryBudget memory;
  const RepairScript script = {{"fill_holes"}};
  const auto result = RepairMesh(
      {.mesh = mesh, .script = &script, .outline = before.holes[1].outline}, progress, memory);
  const auto& outcome = std::get<RepairOutcome>(result);
  ASSERT_EQ(outcome.after.holes.size(), 1U);
  EXPECT_EQ(outcome.after.holes[0].outline, before.holes[0].outline);
}

TEST_F(RepairTest, SaysWhatIsMissing) {
  RepairProgress progress;
  MemoryBudget memory;
  const RepairScript script = {{"stitch"}, {"made_up"}};
  const auto result = RepairMesh(
      {.mesh = BoxShape({0, 0, 0}, {1, 1, 1}).ToMesh(), .script = &script}, progress, memory);
  EXPECT_EQ(std::get<RepairError>(result).kind, RepairError::Kind::kMissingOperation);
  EXPECT_EQ(std::get<RepairError>(result).operation, "made_up");
}

TEST_F(RepairTest, ProgressShowsWhatIsDone) {
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.triangles.pop_back();
  const MeshPtr mesh = shape.ToMesh();
  RepairProgress progress;
  MemoryBudget memory;
  EXPECT_EQ(progress.Look().original, nullptr);
  const auto result = RepairMesh({.mesh = mesh, .script = &StandardRepair()}, progress, memory);
  const RepairProgress::Status status = progress.Look();
  EXPECT_EQ(status.fraction, 1);
  EXPECT_EQ(status.original, mesh);
  EXPECT_EQ(status.mesh, std::get<RepairOutcome>(result).mesh);
  EXPECT_EQ(status.faults_left, 0U);
}

TEST_F(RepairTest, ProgressNeverGoesBack) {
  // Several shells for the library to merge, which counts its own work anew.
  const MeshPtr ball = MakeSphere(10, 100, 50);
  Shape shape;
  for (int i = 0; i < 6; ++i) {
    Shape one;
    one.vertices.assign(ball->vertices().begin(), ball->vertices().end());
    one.triangles.assign(ball->triangles().begin(), ball->triangles().end());
    for (Vec3f& vertex : one.vertices) {
      vertex.x += static_cast<float>(i) * 7;
    }
    shape.Add(one);
  }
  const MeshPtr mesh = shape.ToMesh();
  RepairProgress progress;
  std::atomic<bool> is_done = false;
  std::thread worker([&] {
    MemoryBudget memory;
    EXPECT_TRUE(std::holds_alternative<RepairOutcome>(
        RepairMesh({.mesh = mesh, .script = &StandardRepair()}, progress, memory)));
    is_done = true;
  });
  double last = 0;
  while (!is_done) {
    const double fraction = progress.Look().fraction;
    EXPECT_GE(fraction, last);
    last = fraction;
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
  }
  worker.join();
  EXPECT_EQ(progress.Look().fraction, 1);
}

TEST_F(RepairTest, StoppingKeepsTheFinishedSteps) {
  // Faults for several steps, in enough shells that they take a while.
  Shape shape;
  for (int i = 0; i < 40; ++i) {
    const auto x = static_cast<float>(i * 7);
    Shape box = BoxShape({x, 0, 0}, {x + 10, 10, 10});
    box.triangles.erase(box.triangles.begin() + 3);
    std::swap(box.triangles[5][0], box.triangles[5][1]);
    shape.Add(box);
  }
  const MeshPtr mesh = TakenApart(shape).ToMesh();
  const std::size_t faults = CheckMesh(*mesh).fault_count();
  std::size_t most = 0;
  for (std::size_t wanted = 0; wanted <= 3; ++wanted) {
    RepairProgress progress;
    std::atomic<bool> is_done = false;
    std::variant<RepairOutcome, RepairError> result;
    std::thread worker([&] {
      MemoryBudget memory;
      result = RepairMesh({.mesh = mesh, .script = &StandardRepair()}, progress, memory);
      EXPECT_EQ(memory.used(), 0U);
      is_done = true;
    });
    while (!is_done && progress.Look().changes < wanted) {
      std::this_thread::yield();
    }
    progress.StopHere();
    worker.join();
    const auto& outcome = std::get<RepairOutcome>(result);
    // It may have been faster than this thread.
    if (outcome.was_stopped) {
      EXPECT_LT(outcome.steps.size(), 4U);
    }
    EXPECT_GE(outcome.steps.size(), std::min<std::size_t>(wanted, 3));
    EXPECT_EQ(outcome.mesh == mesh, outcome.steps.empty());
    EXPECT_EQ(outcome.before.fault_count(), faults);
    EXPECT_EQ(outcome.after.fault_count(), CheckMesh(*outcome.mesh).fault_count());
    if (outcome.mesh != mesh) {
      EXPECT_EQ(outcome.sources.size(), outcome.mesh->triangles().size());
    }
    most = std::max(most, outcome.steps.size());
  }
  EXPECT_GT(most, 0U);
}

TEST_F(RepairTest, CancelingWinsOverStopping) {
  RepairProgress progress;
  progress.StopHere();
  progress.Cancel();
  MemoryBudget memory;
  const auto result =
      RepairMesh({.mesh = BoxShape({0, 0, 0}, {1, 1, 1}).ToMesh(), .script = &StandardRepair()},
                 progress, memory);
  EXPECT_EQ(std::get<RepairError>(result).kind, RepairError::Kind::kCanceled);
}

TEST_F(RepairTest, StaysWithinTheMemoryLimit) {
  const MeshPtr sphere = MakeSphere(10, 40, 20);
  Shape shape;
  shape.vertices.assign(sphere->vertices().begin(), sphere->vertices().end());
  shape.triangles.assign(sphere->triangles().begin(), sphere->triangles().end() - 5);
  const MeshPtr mesh = shape.ToMesh();
  MemoryBudget small(100'000);
  RepairProgress progress;
  const auto refused = RepairMesh({.mesh = mesh, .script = &StandardRepair()}, progress, small);
  const auto& error = std::get<RepairError>(refused);
  EXPECT_EQ(error.kind, RepairError::Kind::kOutOfMemory);
  EXPECT_GT(error.needed_bytes, small.limit());
  EXPECT_EQ(small.used(), 0U);

  MemoryBudget enough(EstimateRepairMemory(*mesh, StandardRepair()));
  RepairProgress again;
  EXPECT_TRUE(std::holds_alternative<RepairOutcome>(
      RepairMesh({.mesh = mesh, .script = &StandardRepair()}, again, enough)));
}

// The same set for each operation. See docs/mesh-editing.md, "Tests".
class OperationContractTest : public testing::TestWithParam<const MeshOperation*> {
 protected:
  // Meshes with everything that an operation may meet.
  static std::vector<MeshPtr> Meshes() {
    std::vector<MeshPtr> result;
    Shape box = BoxShape({0, 0, 0}, {10, 10, 10});
    result.push_back(box.ToMesh());
    Shape broken = box;
    broken.triangles.erase(broken.triangles.begin() + 3);
    std::swap(broken.triangles[5][0], broken.triangles[5][1]);
    broken.triangles.push_back(broken.triangles[7]);
    broken.triangles.push_back({1, 1, 2});
    broken.Add(BoxShape({5, 5, 5}, {15, 15, 15}));
    broken.Add(BoxShape({10, 10, 0}, {20, 20, 5}));
    result.push_back(broken.ToMesh());
    result.push_back(TakenApart(broken).ToMesh());
    Shape single;
    single.vertices = {{0, 0, 0}, {1, 0, 0}, {0, 1, 0}, {5, 5, 5}};
    single.triangles = {{0, 1, 2}};
    result.push_back(single.ToMesh());
    single.triangles = {{0, 0, 0}, {1, 1, 2}};
    result.push_back(single.ToMesh());
    // The same triangle twice, once from each side, and a strip that is turned over once.
    single.triangles = {{0, 1, 2}, {0, 2, 1}, {0, 1, 3}, {0, 1, 2}};
    result.push_back(single.ToMesh());
    Shape strip;
    constexpr int kSteps = 30;
    for (int i = 0; i < kSteps; ++i) {
      const double angle = 2 * 3.14159265358979 * i / kSteps;
      for (const double side : {-1.0, 1.0}) {
        const double radius = 10 + side * std::cos(angle / 2);
        strip.vertices.push_back(ToFloat(
            {radius * std::cos(angle), radius * std::sin(angle), side * std::sin(angle / 2)}));
      }
    }
    for (std::uint32_t i = 0; i < kSteps; ++i) {
      const bool is_last = i + 1 == kSteps;
      const std::uint32_t a = i * 2;
      const std::uint32_t c = is_last ? 1 : a + 2;
      const std::uint32_t d = is_last ? 0 : a + 3;
      strip.triangles.push_back({a, a + 1, c});
      strip.triangles.push_back({a + 1, d, c});
    }
    result.push_back(strip.ToMesh());
    // Larger, so that memory is counted in lists and not in odd bytes.
    const MeshPtr ball = MakeSphere(10, 40, 20);
    Shape balls;
    balls.vertices.assign(ball->vertices().begin(), ball->vertices().end());
    balls.triangles.assign(ball->triangles().begin(), ball->triangles().end());
    Shape moved = balls;
    for (Vec3f& vertex : moved.vertices) {
      vertex.x += 7;
      vertex.y += 1;
    }
    balls.triangles.erase(balls.triangles.begin() + 100, balls.triangles.begin() + 103);
    balls.Add(moved);
    balls.Add(BoxShape({3, 3, 3}, {30, 5, 5}));
    balls.Add(BoxShape({40, 0, 0}, {40.1F, 0.1F, 0.00001F}));
    result.push_back(balls.ToMesh());
    return result;
  }

  class Context : public OperationContext {
   public:
    explicit Context(MemoryBudget& memory, int checks_before_cancel = -1)
        : OperationContext(memory), checks_left_(checks_before_cancel) {}
    bool is_canceled() const override {
      if (checks_left_ > 0) {
        --checks_left_;
      }
      return checks_left_ == 0;
    }
    void ReportProgress(double fraction) override {
      EXPECT_GE(fraction, 0);
      EXPECT_LE(fraction, 1);
    }
    void ReportArea(std::span<const std::uint32_t> triangles) override {
      area_.assign(triangles.begin(), triangles.end());
    }
    void SetLibraryWork(const LibraryWork* work) override { has_work_ = work != nullptr; }
    bool has_work() const { return has_work_; }
    const std::vector<std::uint32_t>& area() const { return area_; }

   private:
    mutable int checks_left_;
    bool has_work_ = false;
    std::vector<std::uint32_t> area_;
  };
};

TEST_P(OperationContractTest, GivesACompleteResultAndChangesNothingElse) {
  for (const MeshPtr& mesh : Meshes()) {
    const std::vector<Vec3f> vertices(mesh->vertices().begin(), mesh->vertices().end());
    const std::vector<Triangle> triangles(mesh->triangles().begin(), mesh->triangles().end());
    MemoryBudget memory;
    Context context(memory);
    const auto run =
        GetParam()->Run(*mesh, SelectionFor(*GetParam(), *mesh), SettingsFor(*GetParam()), context);
    EXPECT_TRUE(std::ranges::equal(vertices, mesh->vertices()));
    EXPECT_TRUE(std::ranges::equal(triangles, mesh->triangles()));
    EXPECT_EQ(memory.used(), 0U);
    EXPECT_FALSE(context.has_work());
    for (const std::uint32_t triangle : context.area()) {
      EXPECT_LT(triangle, triangles.size());
    }
    if (const auto* error = std::get_if<OperationError>(&run)) {
      // One mesh consists only of faults. Otherwise, it has to say where it isn't possible.
      if (error->kind != OperationError::Kind::kNothingLeft) {
        EXPECT_EQ(error->kind, OperationError::Kind::kFailed);
        EXPECT_FALSE(error->where.empty());
      }
      continue;
    }
    const auto& result = std::get<OperationResult>(run);
    EXPECT_LE(memory.peak(), GetParam()->EstimateMemory(*mesh, {}) + 20'000);
    if (!result.mesh) {
      continue;
    }
    ASSERT_EQ(result.sources.size(), result.mesh->triangles().size());
    for (std::size_t i = 0; i < result.sources.size(); ++i) {
      const TriangleSource& source = result.sources[i];
      if (source.triangle == TriangleSource::kNew) {
        continue;
      }
      ASSERT_LT(source.triangle, triangles.size());
      for (std::size_t k = 0; k < 3 && !source.is_changed; ++k) {
        const Vec3d now = ToDouble(result.mesh->vertices()[result.mesh->triangles()[i].at(k)]);
        const Vec3d then = ToDouble(vertices[triangles[source.triangle].at(k)]);
        EXPECT_LE(Length(now - then), result.largest_move_mm + 1e-6);
      }
    }
    // The same input gives the same output.
    const auto again = std::get<OperationResult>(GetParam()->Run(
        *mesh, SelectionFor(*GetParam(), *mesh), SettingsFor(*GetParam()), context));
    ASSERT_TRUE(again.mesh);
    EXPECT_TRUE(std::ranges::equal(again.mesh->triangles(), result.mesh->triangles()));
    EXPECT_TRUE(std::ranges::equal(again.mesh->vertices(), result.mesh->vertices()));
    if (!GetParam()->info().settles || GetParam()->info().needs_selection) {
      continue;
    }
    // Doing it twice changes nothing more. Sharing is by position there, so a mesh is good if the
    // second run fixes nothing.
    const auto twice = std::get<OperationResult>(
        GetParam()->Run(*result.mesh, {}, SettingsFor(*GetParam()), context));
    EXPECT_EQ(twice.mesh, nullptr)
        << triangles.size() << " triangles, fixed " << result.fixed << " and then " << twice.fixed;
  }
}

// A side of one was divided again and again.
TEST(SplitSharedTest, TrianglesWithACornerTwiceAreLeftOut) {
  const MeshOperation* const operation = FindOperation("split_shared");
  if (operation == nullptr) {
    GTEST_SKIP() << "split_shared isn't in this build";
  }
  Shape box = BoxShape({0, 0, 0}, {10, 10, 10});
  box.triangles.insert(box.triangles.begin(), {4, 7, 4});
  box.triangles.push_back({0, 1, 2});  // Shares its edges, so there is something to do.
  const MeshPtr mesh = box.ToMesh();
  const RepairScript script = {{"split_shared", {}}};
  const RepairOutcome outcome = Repaired(mesh, script);
  EXPECT_EQ(outcome.mesh->triangles().size(), 12U);
  for (const TriangleSource& source : outcome.sources) {
    EXPECT_GE(source.triangle, 1U);
    EXPECT_LE(source.triangle, 12U);
  }
  EXPECT_TRUE(CheckMesh(*outcome.mesh).is_solid());
}

TEST_P(OperationContractTest, FailsCleanlyWhereverMemoryRunsOut) {
  for (const MeshPtr& mesh : Meshes()) {
    if (mesh->triangles().size() > 200) {
      continue;
    }
    bool has_finished = false;
    for (std::uint64_t request = 0; !has_finished; ++request) {
      ASSERT_LT(request, 5000U);
      MemoryBudget memory;
      memory.RefuseRequest(request);
      Context context(memory);
      const auto run = GetParam()->Run(*mesh, SelectionFor(*GetParam(), *mesh),
                                       SettingsFor(*GetParam()), context);
      EXPECT_EQ(memory.used(), 0U);
      EXPECT_FALSE(context.has_work());
      const auto* error = std::get_if<OperationError>(&run);
      has_finished = error == nullptr || error->kind != OperationError::Kind::kOutOfMemory;
    }
  }
}

TEST_P(OperationContractTest, StopsWheneverItIsCanceled) {
  const MeshPtr mesh = Meshes().back();
  bool has_finished = false;
  for (int checks = 1; !has_finished; checks += 1 + checks / 8) {
    ASSERT_LT(checks, 1'000'000);
    MemoryBudget memory;
    Context context(memory, checks);
    const auto run =
        GetParam()->Run(*mesh, SelectionFor(*GetParam(), *mesh), SettingsFor(*GetParam()), context);
    EXPECT_EQ(memory.used(), 0U);
    EXPECT_FALSE(context.has_work());
    has_finished = std::holds_alternative<OperationResult>(run);
    if (!has_finished) {
      EXPECT_EQ(std::get<OperationError>(run).kind, OperationError::Kind::kCanceled);
    }
  }
}

TEST_P(OperationContractTest, DescribesItself) {
  const OperationInfo& info = GetParam()->info();
  EXPECT_FALSE(info.name.empty());
  EXPECT_FALSE(info.doing.empty());
  EXPECT_EQ(FindOperation(info.id), GetParam());
  for (const SettingInfo& setting : info.settings) {
    EXPECT_FALSE(setting.name.empty());
    EXPECT_LE(setting.minimum, setting.initial);
    EXPECT_GE(setting.maximum, setting.initial);
  }
}

INSTANTIATE_TEST_SUITE_P(AllOperations, OperationContractTest,
                         testing::ValuesIn(AllOperations().begin(), AllOperations().end()),
                         [](const auto& tested) { return std::string(tested.param->info().id); });

}  // namespace
}  // namespace mulciber
