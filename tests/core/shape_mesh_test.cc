// The operations that change how a mesh is divided where it is selected: merge_vertices, add_faces
// and subdivide, and also smooth and simplify for an area.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <set>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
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

OperationResult Take(std::string_view operation, const Mesh& mesh, const MeshSelection& selection,
                     const OperationSettings& settings = {}) {
  MemoryBudget memory;
  PlainContext context(memory);
  auto run = FindOperation(operation)->Run(mesh, selection, settings, context);
  EXPECT_TRUE(std::holds_alternative<OperationResult>(run));
  EXPECT_LE(memory.peak(), FindOperation(operation)->EstimateMemory(mesh, {}) + 20'000);
  return std::get<OperationResult>(std::move(run));
}

double AreaOf(const Mesh& mesh) {
  double area = 0;
  for (const Triangle& t : mesh.triangles()) {
    const Vec3d corner = ToDouble(mesh.vertices()[t[0]]);
    area += Length(Cross(ToDouble(mesh.vertices()[t[1]]) - corner,
                         ToDouble(mesh.vertices()[t[2]]) - corner)) /
            2;
  }
  return area;
}

#define NEEDS(operation)                                   \
  if (FindOperation(operation) == nullptr) {               \
    GTEST_SKIP() << (operation) << " isn't in this build"; \
  }                                                        \
  static_assert(true)

// Its top is triangles 2 and 3, with the corners 4, 5, 7 and 6 around it.
Shape Box() { return BoxShape({0, 0, 0}, {10, 20, 30}); }

TEST(MergeVerticesTest, TheEndsOfAnEdgeMeetInTheMiddle) {
  NEEDS("merge_vertices");
  for (const MeshPtr& mesh : {Box().ToMesh(), TakenApart(Box()).ToMesh()}) {
    MeshSelection edge;
    for (std::uint32_t i = 0; i < mesh->vertices().size(); ++i) {
      const Vec3f& p = mesh->vertices()[i];
      if (p.x == 0 && p.z == 30) {
        edge.vertices.push_back(i);
      }
    }
    const OperationResult result = Take("merge_vertices", *mesh, edge, {{"all", 1}});
    ASSERT_TRUE(result.mesh);
    EXPECT_EQ(result.fixed, 1U);
    EXPECT_EQ(result.mesh->triangles().size(), 10U);
    EXPECT_NEAR(result.largest_move_mm, 10, 1e-6);
    EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
    ASSERT_EQ(result.selected.vertices.size(), 1U);
    EXPECT_EQ(result.mesh->vertices()[result.selected.vertices[0]], (Vec3f{0, 10, 30}));
  }
}

TEST(MergeVerticesTest, OnlyThoseThatAreNear) {
  NEEDS("merge_vertices");
  const MeshPtr ball = MakeSphere(10, 24, 12);
  MeshSelection all;
  for (std::uint32_t i = 0; i < ball->vertices().size(); ++i) {
    all.vertices.push_back(i);
  }
  EXPECT_FALSE(Take("merge_vertices", *ball, all, {{"distance", 0.1}}).mesh);
  // Around the poles, they are 0.68 mm from each other.
  const OperationResult result = Take("merge_vertices", *ball, all, {{"distance", 0.7}});
  ASSERT_TRUE(result.mesh);
  EXPECT_GT(result.fixed, 20U);
  EXPECT_LT(result.fixed, 40U);
  EXPECT_LE(result.largest_move_mm, 0.7);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  // Twice as large in the world.
  EXPECT_FALSE(
      Take("merge_vertices", *ball, all, {{"distance", 0.7}, {"mm_x", 2}, {"mm_y", 2}, {"mm_z", 2}})
          .mesh);
  EXPECT_FALSE(Take("merge_vertices", *ball, {.vertices = {5}}, {{"all", 1}}).mesh);
}

TEST(MergeVerticesTest, FindsTheSameAsLookingAtAllPairs) {
  NEEDS("merge_vertices");
  Shape shape;
  std::uint32_t random = 1;
  const auto next = [&random] {
    random = random * 1664525U + 1013904223U;
    return static_cast<float>(random >> 8U) / static_cast<float>(1U << 24U) * 10 - 5;
  };
  for (std::uint32_t i = 0; i < 300; ++i) {
    shape.vertices.push_back({next(), next(), next()});
    if (i % 3 == 2) {
      shape.triangles.push_back({i - 2, i - 1, i});
    }
  }
  const MeshPtr mesh = shape.ToMesh();
  MeshSelection all;
  for (std::uint32_t i = 0; i < 300; ++i) {
    all.vertices.push_back(i);
  }
  constexpr double kDistance = 0.9;
  std::vector<bool> is_gone(300, false);
  for (std::uint32_t a = 0; a < 300; ++a) {
    for (std::uint32_t b = a + 1; b < 300 && !is_gone[a]; ++b) {
      if (Length(ToDouble(shape.vertices[a]) - ToDouble(shape.vertices[b])) <= kDistance) {
        is_gone[b] = true;
      }
    }
  }
  const OperationResult result = Take("merge_vertices", *mesh, all, {{"distance", kDistance}});
  ASSERT_TRUE(result.mesh);
  EXPECT_EQ(result.fixed, static_cast<std::size_t>(std::ranges::count(is_gone, true)));
}

TEST(SubdivideTest, NothingComesApartAndNothingMoves) {
  NEEDS("subdivide");
  for (const MeshPtr& mesh : {Box().ToMesh(), TakenApart(Box()).ToMesh()}) {
    // The top gets 4 for each, and the sides one more for each edge there.
    const OperationResult top = Take("subdivide", *mesh, {.triangles = {2, 3}});
    ASSERT_TRUE(top.mesh);
    EXPECT_EQ(top.fixed, 5U);
    EXPECT_EQ(top.mesh->triangles().size(), 12U + 2 * 3 + 4);
    EXPECT_EQ(top.selected.triangles.size(), 8U);
    EXPECT_TRUE(CheckMesh(*top.mesh).is_solid());
    EXPECT_NEAR(VolumeOf(*top.mesh), 6000, 1e-3);
    EXPECT_NEAR(AreaOf(*top.mesh), 2200, 1e-3);
    for (const std::uint32_t triangle : top.selected.triangles) {
      EXPECT_TRUE(top.sources[triangle].triangle == 2 || top.sources[triangle].triangle == 3);
    }
  }
}

TEST(SubdivideTest, AsOftenAsWanted) {
  NEEDS("subdivide");
  const MeshPtr mesh = Box().ToMesh();
  std::vector<std::uint32_t> all;
  for (std::uint32_t i = 0; i < 12; ++i) {
    all.push_back(i);
  }
  MemoryBudget memory;
  PlainContext context(memory);
  const auto run =
      FindOperation("subdivide")->Run(*mesh, {.triangles = all}, {{"times", 3}}, context);
  const auto& result = std::get<OperationResult>(run);
  ASSERT_TRUE(result.mesh);
  EXPECT_EQ(result.mesh->triangles().size(), 12U * 64);
  EXPECT_EQ(result.selected.triangles.size(), 12U * 64);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
}

TEST(SubdivideTest, EdgesAloneOrTwoOfATriangle) {
  NEEDS("subdivide");
  const MeshPtr mesh = Box().ToMesh();
  const OperationResult one = Take("subdivide", *mesh, {.edges = {{4, 5}}});
  EXPECT_EQ(one.mesh->triangles().size(), 14U);
  EXPECT_EQ(one.selected.edges.size(), 2U);
  EXPECT_TRUE(CheckMesh(*one.mesh).is_solid());
  EXPECT_NEAR(AreaOf(*one.mesh), 2200, 1e-3);
  const OperationResult two = Take("subdivide", *mesh, {.edges = {{4, 5}, {7, 5}}});
  EXPECT_EQ(two.mesh->triangles().size(), 16U);
  EXPECT_TRUE(CheckMesh(*two.mesh).is_solid());
  EXPECT_NEAR(AreaOf(*two.mesh), 2200, 1e-3);
  EXPECT_FALSE(Take("subdivide", *mesh, {}).mesh);
}

TEST(AddFacesTest, ClosesAnOutline) {
  NEEDS("add_faces");
  Shape open = Box();
  open.triangles.erase(open.triangles.begin() + 2, open.triangles.begin() + 4);
  for (const Shape& shape : {open, TakenApart(open)}) {
    const MeshPtr mesh = shape.ToMesh();
    MeshSelection around;
    for (std::uint32_t i = 0; i < mesh->triangles().size(); ++i) {
      around.triangles.push_back(i);
    }
    const OperationResult result = Take("add_faces", *mesh, around);
    ASSERT_TRUE(result.mesh);
    EXPECT_EQ(result.fixed, 2U);
    EXPECT_EQ(result.selected.triangles.size(), 2U);
    EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
    EXPECT_NEAR(VolumeOf(*result.mesh), 6000, 1e-3);
  }
  // Two edges that meet give a triangle, and one alone gives nothing.
  const MeshPtr mesh = open.ToMesh();
  EXPECT_EQ(Take("add_faces", *mesh, {.edges = {{4, 5}, {5, 7}}}).fixed, 1U);
  EXPECT_FALSE(Take("add_faces", *mesh, {.edges = {{4, 5}}}).mesh);
  // Those that aren't open don't count.
  EXPECT_FALSE(Take("add_faces", *mesh, {.edges = {{0, 1}, {1, 3}}}).mesh);
}

TEST(AddFacesTest, ALargeOutlineOfAnyShapeIsFilledWithoutOverlap) {
  NEEDS("add_faces");
  // A flat star, standing on a point below.
  Shape star;
  constexpr std::uint32_t kCount = 200;
  for (std::uint32_t i = 0; i < kCount; ++i) {
    const double angle = 2 * 3.14159265358979 * i / kCount;
    const double radius = i % 2 == 0 ? 10 : 4;
    star.vertices.push_back(ToFloat({radius * std::cos(angle), radius * std::sin(angle), 0}));
  }
  star.vertices.push_back({0, 0, -10});
  double area = 0;
  MeshSelection rim;
  for (std::uint32_t i = 0; i < kCount; ++i) {
    const std::uint32_t next = (i + 1) % kCount;
    star.triangles.push_back({next, i, kCount});
    rim.edges.push_back({i, next});
    area += Cross(ToDouble(star.vertices[i]), ToDouble(star.vertices[next])).z / 2;
  }
  const MeshPtr mesh = star.ToMesh();
  const OperationResult result = Take("add_faces", *mesh, rim);
  ASSERT_TRUE(result.mesh);
  EXPECT_EQ(result.fixed, kCount - 2);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  EXPECT_NEAR(AreaOf(*result.mesh) - AreaOf(*mesh), area, 1e-3);
}

TEST(AddFacesTest, BridgesTwoOpenings) {
  NEEDS("add_faces");
  Shape lower = Box();
  lower.triangles.erase(lower.triangles.begin() + 2, lower.triangles.begin() + 4);
  Shape upper = BoxShape({0, 0, 40}, {10, 20, 50});
  upper.triangles.erase(upper.triangles.begin(), upper.triangles.begin() + 2);
  Shape both = lower;
  both.Add(upper);
  const MeshPtr mesh = both.ToMesh();
  const MeshSelection rims{
      .edges = {{4, 5}, {5, 7}, {7, 6}, {6, 4}, {8, 9}, {9, 11}, {11, 10}, {10, 8}}};
  const OperationResult result = Take("add_faces", *mesh, rims);
  ASSERT_TRUE(result.mesh);
  EXPECT_EQ(result.fixed, 8U);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  EXPECT_NEAR(VolumeOf(*result.mesh), 10 * 20 * 50, 1e-2);

  // Only one edge on each side.
  const OperationResult strip = Take("add_faces", *mesh, {.edges = {{4, 5}, {8, 9}}});
  ASSERT_TRUE(strip.mesh);
  EXPECT_EQ(strip.fixed, 2U);
  EXPECT_NEAR(AreaOf(*strip.mesh) - AreaOf(*mesh), 100, 1e-3);
  // With more edges on one of them. All are used once, so none faces the wrong way.
  const OperationResult uneven = Take("add_faces", *mesh, {.edges = {{4, 5}, {5, 7}, {8, 9}}});
  ASSERT_TRUE(uneven.mesh);
  EXPECT_EQ(uneven.fixed, 3U);
  EXPECT_EQ(CheckMesh(*uneven.mesh).misfacing_edges, 0U);
}

TEST(AddFacesTest, ThreeOrFourCorners) {
  NEEDS("add_faces");
  Shape open = Box();
  open.triangles.erase(open.triangles.begin() + 2, open.triangles.begin() + 4);
  const MeshPtr mesh = open.ToMesh();
  const OperationResult whole = Take("add_faces", *mesh, {.vertices = {4, 7, 5, 6}});
  ASSERT_TRUE(whole.mesh);
  EXPECT_TRUE(CheckMesh(*whole.mesh).is_solid());
  EXPECT_NEAR(VolumeOf(*whole.mesh), 6000, 1e-3);
  EXPECT_EQ(Take("add_faces", *mesh, {.vertices = {4, 5, 7}}).fixed, 1U);
  EXPECT_FALSE(Take("add_faces", *mesh, {.vertices = {4, 5}}).mesh);
  // This one is there already.
  EXPECT_FALSE(Take("add_faces", *mesh, {.vertices = {0, 2, 3}}).mesh);
}

// A bumpy sheet, taken apart or not. The area is the middle of it.
struct Sheet {
  MeshPtr mesh;
  std::vector<std::uint32_t> area;
};
Sheet MakeSheet(bool is_apart) {
  constexpr std::uint32_t kSize = 24;
  Shape shape;
  for (std::uint32_t y = 0; y <= kSize; ++y) {
    for (std::uint32_t x = 0; x <= kSize; ++x) {
      const float height = (x + y) % 2 == 0 ? 0.0F : 0.02F;
      shape.vertices.push_back({static_cast<float>(x), static_cast<float>(y), height});
    }
  }
  Sheet result;
  for (std::uint32_t y = 0; y < kSize; ++y) {
    for (std::uint32_t x = 0; x < kSize; ++x) {
      const std::uint32_t a = y * (kSize + 1) + x;
      if (x >= 6 && x < 18 && y >= 6 && y < 18) {
        result.area.push_back(static_cast<std::uint32_t>(shape.triangles.size()));
        result.area.push_back(static_cast<std::uint32_t>(shape.triangles.size()) + 1);
      }
      shape.triangles.push_back({a, a + 1, a + kSize + 2});
      shape.triangles.push_back({a, a + kSize + 2, a + kSize + 1});
    }
  }
  result.mesh = (is_apart ? TakenApart(shape) : shape).ToMesh();
  return result;
}

bool IsInMiddle(const Vec3f& p) { return p.x > 6 && p.x < 18 && p.y > 6 && p.y < 18; }

TEST(AreaTest, SimplifyingLeavesTheRestAndTheOutlineInPlace) {
  NEEDS("simplify");
  for (const bool is_apart : {false, true}) {
    const Sheet sheet = MakeSheet(is_apart);
    const OperationResult result =
        Take("simplify", *sheet.mesh, {.triangles = sheet.area}, {{"change_mm", 0.1}});
    if (is_apart) {
      // Triangles that share no corners are all outline, so everything stays.
      EXPECT_FALSE(result.mesh);
      continue;
    }
    ASSERT_TRUE(result.mesh);
    // Only the outline of the whole sheet is open.
    EXPECT_EQ(CheckMesh(*result.mesh).holes.size(), 1U);
    const std::set<std::uint32_t> area(sheet.area.begin(), sheet.area.end());
    std::size_t others = 0;
    for (std::size_t i = 0; i < result.sources.size(); ++i) {
      if (!area.contains(result.sources[i].triangle)) {
        ++others;
        EXPECT_FALSE(result.sources[i].is_changed);
      }
    }
    EXPECT_EQ(others, sheet.mesh->triangles().size() - sheet.area.size());
    EXPECT_LT(result.mesh->triangles().size(), sheet.mesh->triangles().size() * 9 / 10);
  }
}

TEST(AreaTest, SmoothingMovesOnlyWhatIsSelected) {
  NEEDS("smooth");
  for (const bool is_apart : {false, true}) {
    const Sheet sheet = MakeSheet(is_apart);
    MeshSelection corners;
    for (std::uint32_t i = 0; i < sheet.mesh->vertices().size(); ++i) {
      if (IsInMiddle(sheet.mesh->vertices()[i])) {
        corners.vertices.push_back(i);
      }
    }
    for (const MeshSelection& selection : {MeshSelection{.triangles = sheet.area}, corners}) {
      const OperationResult result = Take("smooth", *sheet.mesh, selection, {{"strength", 0.5}});
      ASSERT_TRUE(result.mesh);
      EXPECT_GT(result.largest_move_mm, 0.005);
      for (std::size_t i = 0; i < sheet.mesh->triangles().size(); ++i) {
        for (std::size_t k = 0; k < 3; ++k) {
          const Vec3f& before = sheet.mesh->vertices()[sheet.mesh->triangles()[i].at(k)];
          const Vec3f& after = result.mesh->vertices()[result.mesh->triangles()[i].at(k)];
          if (!IsInMiddle(before)) {
            EXPECT_EQ(before, after);
          }
        }
      }
      EXPECT_FALSE(result.selected.empty());
    }
  }
}

}  // namespace
}  // namespace mulciber
