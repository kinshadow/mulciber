#include "core/document/mesh_change.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/coloring.h"
#include "core/document/mesh_edit.h"
#include "core/mesh_ops/runner/operations.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

constexpr ObjectId kId{1};
constexpr EditedPart kPlace{{kId, 0}, 0};

ElementSet SetOf(const MeshElements& elements, ElementKind kind,
                 const std::vector<std::uint32_t>& chosen) {
  ElementSet result = elements.None(kind);
  for (const std::uint32_t element : chosen) {
    result.Set(element, true);
  }
  return result;
}

// Triangles 2 and 3 are the top.
MeshPtr Box() { return BoxShape({0, 0, 0}, {10, 20, 30}).ToMesh(); }

MeshPtr BoxWithoutTop() {
  Shape box = BoxShape({0, 0, 0}, {10, 20, 30});
  box.triangles.erase(box.triangles.begin() + 2, box.triangles.begin() + 4);
  return box.ToMesh();
}

TEST(MeshChangeTest, SelectionsSurviveTheWayToAnOperationAndBack) {
  for (const MeshPtr& mesh : {Box(), TakenApart(BoxShape({0, 0, 0}, {1, 2, 3})).ToMesh()}) {
    const MeshElements elements(mesh);
    for (const ElementKind kind :
         {ElementKind::kVertex, ElementKind::kEdge, ElementKind::kTriangle, ElementKind::kShell}) {
      const ElementSet set = kind == ElementKind::kShell ? SetOf(elements, kind, {0})
                                                         : SetOf(elements, kind, {1, 4, 6});
      EXPECT_EQ(FromOperation(elements, ForOperation(elements, set), kind), set);
    }
  }
}

TEST(MeshChangeTest, FindsWhatToExtrude) {
  const MeshElements box(Box());
  const ToExtrude top = FindToExtrude(box, SetOf(box, ElementKind::kTriangle, {2, 3}), {});
  EXPECT_EQ(top.selection.triangles, (std::vector<std::uint32_t>{2, 3}));
  EXPECT_NEAR(top.normal.z, 1, 1e-9);
  EXPECT_FALSE(top.is_sheet || top.makes_tips);
  // Vertices with triangles between them count as those.
  EXPECT_EQ(
      FindToExtrude(box, SetOf(box, ElementKind::kVertex, {4, 5, 6, 7}), {}).selection.triangles,
      (std::vector<std::uint32_t>{2, 3}));
  std::uint32_t highest = 0;
  while (box.Position(highest) != Vec3f{10, 20, 30}) {
    ++highest;
  }
  const ToExtrude corner = FindToExtrude(box, SetOf(box, ElementKind::kVertex, {highest}), {});
  EXPECT_TRUE(corner.makes_tips);
  EXPECT_EQ(corner.selection.vertices, (std::vector<std::uint32_t>{box.MeshVertex(highest)}));
  EXPECT_GT(corner.normal.x, 0);
  // Everything looks everywhere.
  const ToExtrude all = FindToExtrude(box, SetOf(box, ElementKind::kShell, {0}), {});
  EXPECT_EQ(all.normal, (Vec3d{0, 0, 1}));
  EXPECT_FALSE(all.is_sheet);

  const MeshElements open(BoxWithoutTop());
  const ToExtrude rim = FindToExtrude(open, SetOf(open, ElementKind::kVertex, {4, 5}), {});
  EXPECT_EQ(rim.selection.edges.size(), 1U);
  EXPECT_EQ(rim.closed_edges, 0U);
  EXPECT_TRUE(FindToExtrude(open, SetOf(open, ElementKind::kShell, {0}), {}).is_sheet);
  EXPECT_EQ(FindToExtrude(box, SetOf(box, ElementKind::kEdge, {0, 1}), {}).closed_edges, 2U);
}

TEST(MeshChangeTest, TheNormalPointsOutwardsInAMirroredPart) {
  const MeshElements box(Box());
  const Matrix4 mirrored = ScalingAround({-1, 1, 1}, {});
  EXPECT_NEAR(FindToExtrude(box, SetOf(box, ElementKind::kTriangle, {2, 3}), mirrored).normal.z, 1,
              1e-9);
}

class ChangedPartTest : public testing::Test {
 protected:
  void SetUp() override {
    if (FindOperation("move_vertices") == nullptr || FindOperation("extrude") == nullptr) {
      GTEST_SKIP();
    }
    Part part;
    part.name = "Box";
    part.mesh = Box();
    // Stretched, turned and moved.
    const Matrix4 transform = Matrix4::Translation({50, 60, 0}) * RotationAround(Axis::kZ, 90, {}) *
                              ScalingAround({2, 1, 1}, {});
    scene_.objects = {Object{kId, "Box", {part}, {{0, transform}}}};
  }

  ChangedObjects Changed(std::string_view operation, const MeshSelection& selection,
                         const std::optional<OperationSettings>& settings) {
    EXPECT_TRUE(settings);
    SolidProgress progress;
    MemoryBudget memory;
    auto run = WithOperation(scene_, kPlace, operation, selection,
                             settings.value_or(OperationSettings()), progress, memory);
    EXPECT_TRUE(std::holds_alternative<ChangedObjects>(run));
    return std::get<ChangedObjects>(std::move(run));
  }

  Matrix4 World() const { return WorldOf(scene_, kPlace); }

  Scene scene_;
};

TEST_F(ChangedPartTest, WhatTheUserWantsIsMeantInTheWorld) {
  const Bounds before = scene_.WorldBounds().value_or(Bounds());
  EXPECT_NEAR(before.size().y, 20, 1e-5);
  const MeshSelection top{.triangles = {2, 3}};
  const ChangedObjects moved =
      Changed("move_vertices", top, SettingsForMoving(World(), Matrix4::Translation({0, 3, 4}), 0));
  const Bounds after = moved.scene.WorldBounds().value_or(Bounds());
  EXPECT_NEAR(after.maximum.y, before.maximum.y + 3, 1e-5);
  EXPECT_NEAR(after.maximum.z, 34, 1e-5);
  EXPECT_EQ(moved.selected.triangles, top.triangles);

  const ChangedObjects pulled =
      Changed("extrude", top, SettingsForExtruding(World(), {.move = {0, 3, 4}}));
  EXPECT_NEAR(pulled.scene.WorldBounds().value_or(Bounds()).maximum.y, before.maximum.y + 3, 1e-5);
  // Each side goes 1 mm outwards, although the mesh is stretched.
  std::vector<std::uint32_t> all;
  for (std::uint32_t i = 0; i < 12; ++i) {
    all.push_back(i);
  }
  const ChangedObjects grown = Changed(
      "extrude", {.triangles = all}, SettingsForExtruding(World(), {.move = {}, .own_way_mm = 1}));
  const Vec3d size = grown.scene.WorldBounds().value_or(Bounds()).size();
  EXPECT_NEAR(size.x, before.size().x + 2, 1e-4);
  EXPECT_NEAR(size.y, before.size().y + 2, 1e-4);
  EXPECT_NEAR(size.z, before.size().z + 2, 1e-4);
}

TEST_F(ChangedPartTest, PaintingMovesWithItsTriangle) {
  // Part of a triangle is painted, so that it matters where its corners are.
  Part& part = scene_.objects[0].parts[0];
  auto colors = std::make_shared<SurfaceColors>();
  colors->paint_text = "4C14C1";
  colors->painted = {{2, 3, 0}, {8, 3, 3}};
  part.surface = colors;
  const ChangedObjects moved =
      Changed("move_vertices", {.triangles = {2, 3}},
              SettingsForMoving(World(), Matrix4::Translation({13, 7, 40}), 0));
  EXPECT_EQ(*moved.scene.objects[0].parts[0].surface, *colors);
  const ChangedObjects pulled =
      Changed("extrude", {.triangles = {2, 3}}, SettingsForExtruding(World(), {.move = {9, 9, 9}}));
  EXPECT_EQ(*pulled.scene.objects[0].parts[0].surface, *colors);
}

TEST(MeshChangeTest, AFlatPartCannotBeChanged) {
  const Matrix4 flat = ScalingAround({1, 1, 0}, {});
  EXPECT_FALSE(SettingsForMoving(flat, {}, 0));
  EXPECT_FALSE(SettingsForExtruding(flat, {.move = {0, 0, 1}}));
}

}  // namespace
}  // namespace mulciber
