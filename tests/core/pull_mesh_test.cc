// The operations that move what is selected in a mesh: move_vertices and extrude.
#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <optional>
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
                     const OperationSettings& settings) {
  MemoryBudget memory;
  PlainContext context(memory);
  auto run = FindOperation(operation)->Run(mesh, selection, settings, context);
  EXPECT_TRUE(std::holds_alternative<OperationResult>(run));
  EXPECT_LE(memory.peak(), FindOperation(operation)->EstimateMemory(mesh, {}) + 20'000);
  return std::get<OperationResult>(std::move(run));
}

class MoveVerticesTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("move_vertices") == nullptr) {
      GTEST_SKIP();
    }
  }
};

class ExtrudeTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("extrude") == nullptr) {
      GTEST_SKIP();
    }
  }
};

// Its top is triangles 2 and 3, and 4 to 7 are the corners there.
MeshPtr Box() { return BoxShape({0, 0, 0}, {10, 20, 30}).ToMesh(); }

// Square, in steps of 1, at height 0.
Shape Sheet(std::uint32_t size) {
  Shape result;
  for (std::uint32_t y = 0; y <= size; ++y) {
    for (std::uint32_t x = 0; x <= size; ++x) {
      result.vertices.push_back({static_cast<float>(x), static_cast<float>(y), 0});
    }
  }
  for (std::uint32_t y = 0; y < size; ++y) {
    for (std::uint32_t x = 0; x < size; ++x) {
      const std::uint32_t a = y * (size + 1) + x;
      result.triangles.push_back({a, a + 1, a + size + 2});
      result.triangles.push_back({a, a + size + 2, a + size + 1});
    }
  }
  return result;
}

TEST_F(MoveVerticesTest, MovesOnlyWhatIsSelected) {
  const OperationResult result = Take("move_vertices", *Box(), {.triangles = {2, 3}},
                                      {{"move_x", 1}, {"move_y", 2}, {"move_z", 5}});
  ASSERT_TRUE(result.mesh);
  EXPECT_EQ(result.mesh->bounds(), (Bounds{{0, 0, 0}, {11, 22, 35}}));
  EXPECT_NEAR(VolumeOf(*result.mesh), 10 * 20 * 35, 0.01);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  EXPECT_EQ(result.fixed, 4U);
  EXPECT_NEAR(result.largest_move_mm, std::sqrt(30.0), 1e-5);
  EXPECT_EQ(result.selected.triangles, (std::vector<std::uint32_t>{2, 3}));
}

TEST_F(MoveVerticesTest, ScalesAndTurns) {
  // The top half as wide, around its middle.
  const OperationSettings half = {
      {"x_from_x", 0.5}, {"y_from_y", 0.5}, {"move_x", 2.5}, {"move_y", 5}, {"move_z", 0}};
  const OperationResult pyramid = Take("move_vertices", *Box(), {.triangles = {2, 3}}, half);
  EXPECT_NEAR(VolumeOf(*pyramid.mesh), 30.0 / 3 * (200 + 50 + 100), 0.01);
  // A quarter turn of everything, from x to y.
  std::vector<std::uint32_t> all = {0, 1, 2, 3, 4, 5, 6, 7};
  const OperationResult turned =
      Take("move_vertices", *Box(), {.vertices = std::move(all)},
           {{"x_from_x", 0}, {"y_from_y", 0}, {"x_from_y", -1}, {"y_from_x", 1}, {"move_z", 0}});
  EXPECT_EQ(turned.mesh->bounds(), (Bounds{{-20, 0, 0}, {0, 10, 30}}));
  EXPECT_NEAR(VolumeOf(*turned.mesh), 6000, 0.01);
}

TEST_F(MoveVerticesTest, CornersInTheSamePlaceStayTogether) {
  const MeshPtr apart = TakenApart(BoxShape({0, 0, 0}, {10, 20, 30})).ToMesh();
  const OperationResult result =
      Take("move_vertices", *apart, {.edges = {{6, 7}}}, {{"move_z", 5}});
  EXPECT_EQ(result.fixed, 2U);
  for (std::size_t i = 0; i < apart->vertices().size(); ++i) {
    const auto is_at = [&](std::size_t other) {
      return apart->vertices()[i] == apart->vertices()[other];
    };
    const bool moves = is_at(6) || is_at(7);
    EXPECT_EQ(result.mesh->vertices()[i].z, apart->vertices()[i].z + (moves ? 5 : 0));
  }
}

TEST_F(MoveVerticesTest, TheSurroundingsFollowSoftly) {
  constexpr std::uint32_t kSize = 20;
  const MeshPtr sheet = Sheet(kSize).ToMesh();
  constexpr std::uint32_t kMiddle = 10 * (kSize + 1) + 10;
  const auto height = [](const Mesh& mesh, std::uint32_t x, std::uint32_t y) {
    return mesh.vertices()[y * (kSize + 1) + x].z;
  };
  const OperationResult round =
      Take("move_vertices", *sheet, {.vertices = {kMiddle}}, {{"move_z", 4}, {"reach", 5}});
  EXPECT_EQ(height(*round.mesh, 10, 10), 4);
  for (std::uint32_t i = 11; i < 15; ++i) {
    EXPECT_LT(height(*round.mesh, i, 10), height(*round.mesh, i - 1, 10));
    EXPECT_GT(height(*round.mesh, i, 10), 0);
    EXPECT_EQ(height(*round.mesh, i, 10), height(*round.mesh, 10, i));
    EXPECT_EQ(height(*round.mesh, i, 10), height(*round.mesh, 20 - i, 10));
  }
  EXPECT_EQ(height(*round.mesh, 15, 10), 0);
  // Straight, and not along the edges: this one is 4.24 away.
  EXPECT_GT(height(*round.mesh, 13, 13), 0);
  // The mesh is stretched along x, so that fewer of its units are within reach there.
  const OperationResult stretched = Take("move_vertices", *sheet, {.vertices = {kMiddle}},
                                         {{"move_z", 4}, {"reach", 5}, {"mm_x", 2}});
  EXPECT_GT(height(*stretched.mesh, 12, 10), 0);
  EXPECT_EQ(height(*stretched.mesh, 13, 10), 0);
  EXPECT_GT(height(*stretched.mesh, 10, 14), 0);
}

TEST_F(MoveVerticesTest, TheOtherSideOfAThinWallStays) {
  Shape walls = Sheet(20);
  Shape other = Sheet(20);
  other.TurnOver();
  for (Vec3f& vertex : other.vertices) {
    vertex.z = -0.5F;
  }
  walls.Add(other);
  const OperationResult result =
      Take("move_vertices", *walls.ToMesh(), {.vertices = {220}}, {{"move_z", 4}, {"reach", 5}});
  EXPECT_EQ(result.mesh->vertices()[220].z, 4);
  for (std::size_t i = 441; i < 882; ++i) {
    EXPECT_EQ(result.mesh->vertices()[i].z, -0.5F);
  }
}

TEST_F(ExtrudeTest, AClosedMeshStaysClosed) {
  const OperationResult up = Take("extrude", *Box(), {.triangles = {2, 3}}, {{"distance", 5}});
  EXPECT_TRUE(CheckMesh(*up.mesh).is_solid());
  EXPECT_NEAR(VolumeOf(*up.mesh), 10 * 20 * 35, 0.01);
  EXPECT_EQ(up.mesh->triangles().size(), 12U + 8U);
  EXPECT_EQ(up.selected.triangles, (std::vector<std::uint32_t>{2, 3}));
  EXPECT_EQ(up.sources[2], (TriangleSource{2, false}));
  EXPECT_EQ(up.sources[12].triangle, TriangleSource::kNew);
  // Pushed in, and to the side.
  const OperationResult in = Take("extrude", *Box(), {.triangles = {2, 3}}, {{"distance", -5}});
  EXPECT_NEAR(VolumeOf(*in.mesh), 10 * 20 * 25, 0.01);
  const OperationResult leaning = Take("extrude", *Box(), {.triangles = {2, 3}},
                                       {{"distance", 0}, {"move_x", 3}, {"move_z", 5}});
  EXPECT_NEAR(VolumeOf(*leaning.mesh), 10 * 20 * 35, 0.01);
  EXPECT_EQ(leaning.mesh->bounds().maximum, (Vec3d{13, 20, 35}));
  EXPECT_TRUE(CheckMesh(*leaning.mesh).is_solid());
}

TEST_F(ExtrudeTest, WorksOnTrianglesThatOnlyTouch) {
  const MeshPtr apart = TakenApart(BoxShape({0, 0, 0}, {10, 20, 30})).ToMesh();
  const OperationResult result = Take("extrude", *apart, {.triangles = {2, 3}}, {{"distance", 5}});
  EXPECT_NEAR(VolumeOf(*result.mesh), 10 * 20 * 35, 0.01);
  // Without a wall between the two triangles.
  EXPECT_EQ(result.mesh->triangles().size(), 12U + 8U);
}

TEST_F(ExtrudeTest, EachCornerCanGoItsOwnWay) {
  // Three sides that meet at a corner, which so goes along all of them.
  const OperationResult corner =
      Take("extrude", *Box(), {.triangles = {2, 3, 6, 7, 8, 9}}, {{"distance", 2}});
  EXPECT_TRUE(CheckMesh(*corner.mesh).is_solid());
  EXPECT_NEAR(corner.mesh->bounds().maximum.x, 12, 1e-5);
  EXPECT_NEAR(corner.mesh->bounds().maximum.y, 22, 1e-5);
  EXPECT_NEAR(corner.mesh->bounds().maximum.z, 32, 1e-5);
  // Everything: the whole box grows, and nothing has to be added.
  std::vector<std::uint32_t> all;
  for (std::uint32_t i = 0; i < 12; ++i) {
    all.push_back(i);
  }
  const OperationResult grown = Take("extrude", *Box(), {.triangles = all}, {{"distance", 2}});
  EXPECT_EQ(grown.mesh->triangles().size(), 12U);
  EXPECT_NEAR(VolumeOf(*grown.mesh), 14 * 24 * 34, 0.05);
  // Drawn twice as long along x, a millimeter is half a unit there.
  const OperationResult stretched =
      Take("extrude", *Box(), {.triangles = all}, {{"distance", 2}, {"mm_x", 2}});
  EXPECT_NEAR(stretched.mesh->bounds().maximum.x, 11, 1e-5);
  EXPECT_NEAR(stretched.mesh->bounds().maximum.y, 22, 1e-5);
}

TEST_F(ExtrudeTest, ASheetBecomesASolid) {
  const Shape sheet = Sheet(4);
  std::vector<std::uint32_t> all;
  for (std::uint32_t i = 0; i < sheet.triangles.size(); ++i) {
    all.push_back(i);
  }
  for (const double distance : {3.0, -3.0}) {
    const OperationResult solid = Take("extrude", *sheet.ToMesh(), {.triangles = all},
                                       {{"distance", distance}, {"keeps_original", 1}});
    EXPECT_TRUE(CheckMesh(*solid.mesh).is_solid());
    EXPECT_NEAR(VolumeOf(*solid.mesh), 4 * 4 * 3, 1e-3);
  }
  const OperationResult open =
      Take("extrude", *sheet.ToMesh(), {.triangles = all}, {{"distance", 3}});
  EXPECT_EQ(CheckMesh(*open.mesh).holes.size(), 1U);
  // What is joined to a surface on one side can't become a solid like that.
  const OperationResult joined = Take("extrude", *sheet.ToMesh(), {.triangles = {0, 1}},
                                      {{"distance", 3}, {"keeps_original", 1}});
  EXPECT_EQ(joined.mesh->triangles().size(), all.size() + 8);
}

TEST_F(ExtrudeTest, OpenEdgesGetAStrip) {
  Shape open = BoxShape({0, 0, 0}, {10, 20, 30});
  open.triangles.erase(open.triangles.begin() + 2, open.triangles.begin() + 4);
  const OperationResult result =
      Take("extrude", *open.ToMesh(), {.edges = {{4, 5}, {5, 7}, {6, 7}, {4, 6}}},
           {{"distance", 0}, {"move_z", 5}});
  const MeshReport report = CheckMesh(*result.mesh);
  EXPECT_EQ(report.holes.size(), 1U);
  EXPECT_EQ(report.misfacing_edges, 0U);
  EXPECT_EQ(result.mesh->bounds().maximum.z, 35);
  EXPECT_EQ(result.mesh->triangles().size(), 10U + 8U);
  ASSERT_EQ(result.selected.edges.size(), 4U);
  for (const auto& [a, b] : result.selected.edges) {
    EXPECT_EQ(result.mesh->vertices()[a].z, 35);
    EXPECT_EQ(result.mesh->vertices()[b].z, 35);
  }
}

TEST_F(ExtrudeTest, ACornerGetsASmallFace) {
  const OperationResult result =
      Take("extrude", *Box(), {.vertices = {7}}, {{"distance", 0}, {"move_z", 5}, {"tip", 2}});
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  EXPECT_EQ(result.mesh->bounds(), (Bounds{{0, 0, 0}, {10, 20, 35}}));
  EXPECT_TRUE(result.selected.triangles.empty());
  ASSERT_EQ(result.selected.vertices.size(), 1U);
  EXPECT_EQ(result.mesh->vertices()[result.selected.vertices[0]], (Vec3f{10, 20, 35}));
  // The part of the top that goes up is two triangles, with sides of 2 along the edges and along
  // the diagonal between them.
  const double area = 2 * 2 / 2.0 * (10 + 20) / std::hypot(10, 20);
  EXPECT_NEAR(VolumeOf(*result.mesh), 6000 + area * 5, 0.01);
  // All corners at once, so that each triangle is cut three times.
  const OperationResult all = Take("extrude", *Box(), {.vertices = {0, 1, 2, 3, 4, 5, 6, 7}},
                                   {{"distance", 1}, {"tip", 100}});
  EXPECT_TRUE(CheckMesh(*all.mesh).is_solid());
  EXPECT_GT(VolumeOf(*all.mesh), 6000);
}

TEST_F(ExtrudeTest, NothingHappensWithoutAWay) {
  EXPECT_FALSE(Take("extrude", *Box(), {.triangles = {2, 3}}, {{"distance", 0}}).mesh);
  EXPECT_FALSE(Take("extrude", *Box(), {}, {{"distance", 5}}).mesh);
  EXPECT_FALSE(Take("extrude", *Box(), {.triangles = {99}, .edges = {{0, 99}}}, {}).mesh);
}

}  // namespace
}  // namespace mulciber
