#include "core/document/saved_selection.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <variant>
#include <vector>

#include "core/document/mesh_change.h"
#include "core/document/mesh_edit.h"
#include "core/mesh_ops/runner/operations.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

constexpr EditedPart kPlace{{ObjectId{1}, 0}, 0};

ElementSet SetOf(const MeshElements& elements, ElementKind kind,
                 const std::vector<std::uint32_t>& chosen) {
  ElementSet result = elements.None(kind);
  for (const std::uint32_t element : chosen) {
    result.Set(element, true);
  }
  return result;
}

MeshPtr Box() { return BoxShape({0, 0, 0}, {10, 20, 30}).ToMesh(); }

ChangedObjects Changed(const MeshPtr& mesh, std::string_view operation,
                       const MeshSelection& selection, const OperationSettings& settings = {}) {
  Part part;
  part.mesh = mesh;
  Object object;
  object.id = ObjectId{1};
  object.parts = {part};
  object.instances = {{}};
  Scene scene;
  scene.objects = {object};
  SolidProgress progress;
  MemoryBudget memory;
  return std::get<ChangedObjects>(
      WithOperation(scene, kPlace, operation, selection, settings, progress, memory));
}

// The places of the vertices that belong to it.
std::vector<Vec3f> PlacesOf(const MeshElements& elements, const ElementSet& set) {
  std::vector<Vec3f> result;
  for (const std::uint32_t vertex : elements.Converted(set, ElementKind::kVertex).Elements()) {
    result.push_back(elements.Position(vertex));
  }
  return result;
}

TEST(SavedSelectionTest, FollowsWhatIsMoved) {
  if (FindOperation("move_vertices") == nullptr) {
    GTEST_SKIP() << "move_vertices isn't in this build";
  }
  const MeshElements before(Box());
  const ChangedObjects changed =
      Changed(before.mesh(), "move_vertices", {.triangles = {2, 3}}, {{"move_z", 5}});
  ASSERT_TRUE(changed.is_changed);
  const MeshElements after(changed.scene.objects[0].parts[0].mesh);
  for (const ElementKind kind :
       {ElementKind::kVertex, ElementKind::kEdge, ElementKind::kTriangle}) {
    const ElementSet top = before.Converted(SetOf(before, ElementKind::kTriangle, {2, 3}), kind);
    const ElementSet carried = CarriedOver(top, before, after, changed.sources);
    EXPECT_EQ(carried.count(), top.count());
    for (const Vec3f& place : PlacesOf(after, carried)) {
      EXPECT_EQ(place.z, 35);
    }
    // Nothing is there any more, so without the sources it is lost.
    EXPECT_TRUE(CarriedOver(top, before, after, {}).empty());
  }
}

TEST(SavedSelectionTest, KeepsWhatIsLeftAfterDeleting) {
  if (FindOperation("delete") == nullptr) {
    GTEST_SKIP() << "delete isn't in this build";
  }
  // Also if corners are taken apart, so that vertices have other numbers.
  for (const MeshPtr& mesh : {Box(), TakenApart(BoxShape({0, 0, 0}, {10, 20, 30})).ToMesh()}) {
    const MeshElements before(mesh);
    const ChangedObjects changed = Changed(mesh, "delete", {.triangles = {0, 1, 4}});
    const MeshElements after(changed.scene.objects[0].parts[0].mesh);
    for (const auto& sources : {changed.sources, std::vector<TriangleSource>()}) {
      const ElementSet carried =
          CarriedOver(SetOf(before, ElementKind::kTriangle, {1, 2, 3, 4}), before, after, sources);
      EXPECT_EQ(carried.Elements(), (std::vector<std::uint32_t>{0, 1}));
      const ElementSet gone =
          CarriedOver(SetOf(before, ElementKind::kTriangle, {0, 1}), before, after, sources);
      EXPECT_TRUE(gone.empty());
      const ElementSet edges =
          before.Converted(SetOf(before, ElementKind::kTriangle, {2, 3}), ElementKind::kEdge);
      const ElementSet same = CarriedOver(edges, before, after, sources);
      EXPECT_EQ(same.count(), 5U);
      EXPECT_EQ(PlacesOf(after, same).size(), 4U);
    }
  }
}

TEST(SavedSelectionTest, ComesBackWithTheMeshFromBefore) {
  const MeshElements before(Box());
  Shape shape = BoxShape({0, 0, 0}, {10, 20, 30});
  shape.triangles.erase(shape.triangles.begin() + 2, shape.triangles.begin() + 4);
  const MeshElements after(shape.ToMesh());
  const ElementSet top = SetOf(before, ElementKind::kTriangle, {2, 3});
  const ElementSet side = SetOf(before, ElementKind::kTriangle, {4, 5});

  auto saved = CarriedOver(
      {{.id = 1, .name = "Top", .elements = top}, {.id = 2, .name = "Side", .elements = side}},
      before, after, {});
  ASSERT_EQ(saved.size(), 2U);
  EXPECT_TRUE(saved[0].elements.empty());
  EXPECT_EQ(saved[1].elements.Elements(), (std::vector<std::uint32_t>{2, 3}));
  saved = CarriedOver(saved, after, before, {});
  EXPECT_EQ(saved[0].elements, top);
  EXPECT_EQ(saved[1].elements, side);
  // And forward again.
  saved = CarriedOver(saved, before, after, {});
  EXPECT_TRUE(saved[0].elements.empty());
  EXPECT_EQ(saved[1].elements.count(), 2U);
  EXPECT_EQ(saved[1].earlier.size(), 2U);
}

}  // namespace
}  // namespace mulciber
