#include "core/document/mesh_extract.h"

#include <gtest/gtest.h>

#include <initializer_list>

#include "core/document/coloring.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

constexpr ObjectId kId{1};
constexpr Color kRed{255, 0, 0, 255};

ExtractedParts Take(const Part& part, std::initializer_list<std::uint32_t> triangles,
                    const ExtractOptions& options) {
  const MeshElements elements(part.mesh);
  ElementSet set = elements.None(ElementKind::kTriangle);
  for (const std::uint32_t triangle : triangles) {
    set.Set(triangle, true);
  }
  SolidProgress progress;
  MemoryBudget memory;
  auto run = Extract(part, elements, set, options, progress, memory);
  const auto* const result = std::get_if<ExtractedParts>(&run);
  EXPECT_NE(result, nullptr);
  return result != nullptr ? *result : ExtractedParts();
}

Part BoxPart() {
  Part result;
  result.name = "Box";
  result.mesh = BoxShape({0, 0, 0}, {10, 10, 10}).ToMesh();
  result.primitive = DefaultPrimitive(PrimitiveShape::kBox);
  return result;
}

TEST(MeshExtractTest, WhatIsTakenLeavesTheRest) {
  Scene scene;
  scene.objects = {Object{kId, "Box", {BoxPart()}, {{}}}};
  const std::vector<std::uint32_t> colored = {2, 5};
  scene = WithTrianglesColored(scene, kId, 0, colored, kRed);
  const ExtractedParts parts = Take(scene.objects[0].parts[0], {2, 3}, {});
  ASSERT_TRUE(parts.rest);
  ASSERT_EQ(parts.pieces.size(), 1U);
  EXPECT_EQ(parts.rest->mesh->triangles().size(), 10U);
  EXPECT_EQ(parts.pieces[0].mesh->triangles().size(), 2U);
  EXPECT_FALSE(parts.pieces[0].primitive || parts.rest->primitive);
  // Each keeps its color.
  ASSERT_TRUE(parts.rest->surface && parts.pieces[0].surface);
  ASSERT_EQ(parts.rest->surface->corners.size(), 1U);
  EXPECT_EQ(parts.rest->surface->corners[0].triangle, 3U);
  ASSERT_EQ(parts.pieces[0].surface->corners.size(), 1U);
  EXPECT_EQ(parts.pieces[0].surface->corners[0].triangle, 0U);
}

TEST(MeshExtractTest, TheOriginalCanStay) {
  const ExtractedParts parts =
      Take(BoxPart(), {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, {.keeps_original = true});
  EXPECT_FALSE(parts.rest);
  ASSERT_EQ(parts.pieces.size(), 1U);
  EXPECT_TRUE(CheckMesh(*parts.pieces[0].mesh).is_solid());
}

TEST(MeshExtractTest, GroupsCanBeTakenOneByOne) {
  EXPECT_EQ(Take(BoxPart(), {0, 1, 2, 3}, {.divides = true}).pieces.size(), 2U);
  EXPECT_EQ(Take(BoxPart(), {0, 1, 2, 3}, {.divides = false}).pieces.size(), 1U);
}

TEST(MeshExtractTest, ClosesOnlyWhatItOpened) {
  if (FindOperation("fill_holes") == nullptr) {
    GTEST_SKIP() << "fill_holes isn't in this build";
  }
  // A step at the side of a box, which has a hole in its top.
  Part part;
  Shape shape = BoxShape({0, 0, 0}, {10, 10, 10});
  shape.Add(BoxShape({20, 0, 0}, {30, 10, 10}));
  shape.triangles.erase(shape.triangles.begin() + 2);
  part.mesh = shape.ToMesh();
  // Three sides that meet in a corner of the first.
  const ExtractedParts parts = Take(part, {0, 1, 3, 4, 5, 6}, {.closes = true});
  ASSERT_TRUE(parts.rest);
  ASSERT_EQ(parts.pieces.size(), 1U);
  EXPECT_GT(parts.pieces[0].mesh->triangles().size(), 6U);
  EXPECT_LE(CheckMesh(*parts.pieces[0].mesh).holes.size(), 1U);

  const Part whole = BoxPart();
  const ExtractedParts closed = Take(whole, {0, 1, 4, 5}, {.closes = true});
  ASSERT_TRUE(closed.rest);
  EXPECT_TRUE(CheckMesh(*closed.rest->mesh).is_solid());
  EXPECT_TRUE(CheckMesh(*closed.pieces[0].mesh).is_solid());
  EXPECT_NEAR(VolumeOf(*closed.rest->mesh) + VolumeOf(*closed.pieces[0].mesh), 1000, 1e-3);
}

TEST(MeshExtractTest, RefusesWhatLeavesNothing) {
  const Part part = BoxPart();
  const MeshElements elements(part.mesh);
  SolidProgress progress;
  MemoryBudget memory;
  const ElementSet none = elements.None(ElementKind::kTriangle);
  const auto run = [&](const ElementSet& set) {
    return std::get<ObjectChangeError>(Extract(part, elements, set, {}, progress, memory));
  };
  EXPECT_EQ(run(none), ObjectChangeError::kNothingLeft);
  EXPECT_EQ(run(elements.Inverted(none)), ObjectChangeError::kNothingLeft);
}

TEST(MeshExtractTest, NewObjectsAndPartsStayInTheSamePlace) {
  Scene scene;
  Part part = BoxPart();
  part.transform = Matrix4::Translation({3, 0, 0});
  scene.objects = {
      Object{kId, "Two", {BoxPart(), part}, {{0, Matrix4::Translation({9, 0, 0})}, {}}},
      Object{ObjectId{2}, "Last", {BoxPart()}, {{}}}};
  const EditedPart place{{kId, 0}, 1};
  const ExtractedParts parts = Take(part, {2, 3}, {});
  std::uint64_t next = 10;
  const auto new_id = [&next] { return ObjectId{next++}; };

  const Scene objects = WithExtracted(scene, place, parts, false, "Piece", new_id);
  ASSERT_EQ(objects.objects.size(), 3U);
  const Object& added = objects.objects[1];
  EXPECT_EQ(added.id, ObjectId{10});
  EXPECT_EQ(added.name, "Piece");
  ASSERT_EQ(added.instances.size(), 2U);
  EXPECT_EQ(WorldOf(objects, {{added.id, 0}, 0}), WorldOf(scene, place));
  EXPECT_EQ(objects.objects[0].parts[1].mesh->triangles().size(), 10U);

  const Scene as_part = WithExtracted(scene, place, parts, true, "Piece", new_id);
  ASSERT_EQ(as_part.objects.size(), 2U);
  ASSERT_EQ(as_part.objects[0].parts.size(), 3U);
  EXPECT_EQ(as_part.objects[0].parts[2].name, "Piece");
  EXPECT_EQ(WorldOf(as_part, {{kId, 0}, 2}), WorldOf(scene, place));
}

}  // namespace
}  // namespace mulciber
