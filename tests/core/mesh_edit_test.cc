#include "core/document/mesh_edit.h"

#include <gtest/gtest.h>

#include <variant>

#include "core/document/coloring.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

constexpr ObjectId kId{1};
constexpr Color kRed{255, 0, 0, 255};

Scene TwoCopies() {
  Scene scene;
  Part box;
  box.name = "Box";
  box.mesh = MakeBox({10, 20, 30});
  box.primitive = DefaultPrimitive(PrimitiveShape::kBox);
  scene.objects = {Object{kId, "Box", {box, box}, {{}, {0, Matrix4::Translation({90, 0, 0})}}},
                   Object{ObjectId{2}, "Other", {box}, {{}}}};
  return scene;
}

TEST(MeshEditTest, FindsOnlyWhatIsThere) {
  const Scene scene = TwoCopies();
  EXPECT_NE(FindPart(scene, {{kId, 1}, 1}), nullptr);
  EXPECT_EQ(FindPart(scene, {{kId, 2}, 1}), nullptr);
  EXPECT_EQ(FindPart(scene, {{kId, 1}, 2}), nullptr);
  EXPECT_EQ(FindPart(scene, {{ObjectId{7}, 0}, 0}), nullptr);
  EXPECT_FALSE(WithNothingElse(scene, {{kId, 1}, 2}));
  const auto alone = WithNothingElse(scene, {{kId, 1}, 1});
  ASSERT_TRUE(alone);
  ASSERT_EQ(alone->objects.size(), 1U);
  EXPECT_EQ(alone->objects[0].parts.size(), 1U);
  EXPECT_EQ(WorldOf(*alone, {{kId, 0}, 0}), WorldOf(scene, {{kId, 1}, 1}));
}

TEST(MeshEditTest, ACopyCanBeMadeAnObjectOfItsOwn) {
  const Scene scene = TwoCopies();
  const auto separate = WithCopyAlone(scene, {kId, 1}, ObjectId{9});
  ASSERT_TRUE(separate);
  ASSERT_EQ(separate->objects.size(), 3U);
  EXPECT_EQ(separate->objects[0].instances.size(), 1U);
  EXPECT_EQ(separate->objects[1].id, ObjectId{9});
  EXPECT_EQ(separate->objects[1].instances[0], scene.objects[0].instances[1]);
  EXPECT_EQ(separate->objects[1].parts, scene.objects[0].parts);
  EXPECT_FALSE(WithCopyAlone(*separate, {kId, 0}, ObjectId{10}));
}

TEST(MeshEditTest, DeletingKeepsTheColorsOfTheRest) {
  if (FindOperation("delete") == nullptr) {
    GTEST_SKIP() << "delete isn't in this build";
  }
  const std::vector<std::uint32_t> colored = {1, 5};
  const Scene scene = WithTrianglesColored(TwoCopies(), kId, 1, colored, kRed);
  SolidProgress progress;
  MemoryBudget memory;
  const auto run = WithOperation(scene, {{kId, 0}, 1}, "delete",
                                 {.triangles = {0, 1, 3}, .edges = {}}, {}, progress, memory);
  ASSERT_TRUE(std::holds_alternative<ChangedObjects>(run));
  const auto& changed = std::get<ChangedObjects>(run);
  EXPECT_TRUE(changed.is_changed);
  const Part& part = changed.scene.objects[0].parts[1];
  EXPECT_EQ(part.mesh->triangles().size(), 9U);
  EXPECT_FALSE(part.primitive);
  EXPECT_FALSE(CheckMesh(*part.mesh).is_solid());
  // What was the sixth is the third now.
  ASSERT_TRUE(part.surface);
  ASSERT_EQ(part.surface->corners.size(), 1U);
  EXPECT_EQ(part.surface->corners[0].triangle, 2U);
  // The other parts are as they were.
  EXPECT_EQ(changed.scene.objects[0].parts[0], scene.objects[0].parts[0]);
  EXPECT_EQ(changed.scene.objects[1], scene.objects[1]);
}

TEST(MeshEditTest, SaysWhyNothingWasDone) {
  if (FindOperation("delete") == nullptr) {
    GTEST_SKIP() << "delete isn't in this build";
  }
  const Scene scene = TwoCopies();
  SolidProgress progress;
  MemoryBudget memory;
  const auto run = [&](std::string_view operation, std::size_t part, std::uint32_t count) {
    MeshSelection selection;
    for (std::uint32_t i = 0; i < count; ++i) {
      selection.triangles.push_back(i);
    }
    return WithOperation(scene, {{kId, 0}, part}, operation, selection, {}, progress, memory);
  };
  EXPECT_FALSE(std::get<ChangedObjects>(run("delete", 0, 0)).is_changed);
  EXPECT_EQ(std::get<ObjectChangeError>(run("delete", 0, 12)), ObjectChangeError::kNothingLeft);
  EXPECT_EQ(std::get<ObjectChangeError>(run("delete", 5, 1)), ObjectChangeError::kFailed);
  EXPECT_EQ(std::get<ObjectChangeError>(run("nothing", 0, 1)), ObjectChangeError::kNotInThisBuild);
}

TEST(MeshEditTest, FindsTheElementAtAPoint) {
  const MeshElements elements(
      std::get<MeshPtr>(Mesh::Create({{0, 0, 0}, {10, 0, 0}, {0, 10, 0}}, {{0, 1, 2}})));
  const auto position = [&](std::uint32_t vertex) { return ToDouble(elements.Position(vertex)); };
  const auto at = [&](ElementKind kind, const Vec3d& point, const Matrix4& world = {}) {
    return ElementAt(elements, kind, 0, point, world);
  };
  EXPECT_EQ(at(ElementKind::kTriangle, {1, 1, 0}), 0U);
  EXPECT_EQ(at(ElementKind::kShell, {1, 1, 0}), 0U);
  EXPECT_EQ(position(at(ElementKind::kVertex, {1, 7, 0})), (Vec3d{0, 10, 0}));
  const auto along_x = elements.edges()[at(ElementKind::kEdge, {4, 1, 0})];
  EXPECT_EQ(position(along_x[0]).y, 0);
  EXPECT_EQ(position(along_x[1]).y, 0);
  Matrix4 wide;
  wide.at(0, 0) = 3;
  // What is near is measured where the part is, not in its mesh.
  EXPECT_EQ(position(at(ElementKind::kVertex, {4, 9, 0}, wide)), (Vec3d{0, 10, 0}));
  EXPECT_EQ(position(at(ElementKind::kVertex, {16, 0, 0}, wide)), (Vec3d{10, 0, 0}));
}

TEST(MeshEditTest, ManyVerticesAreShownAsAnArea) {
  const MeshElements elements(MakeSphere(10, 300, 150));
  const ElementSet all = elements.Inverted(elements.None(ElementKind::kVertex));
  ASSERT_GT(all.count(), ElementLook::kMostPoints);
  const ElementLook look = LookOf(elements, all, Matrix4());
  EXPECT_TRUE(look.points.empty());
  EXPECT_EQ(look.facets.size(), elements.CountOf(ElementKind::kTriangle));
}

TEST(MeshEditTest, ClosedSurfacesAreShownWithAnOutline) {
  for (const ElementKind kind : {ElementKind::kShell, ElementKind::kTriangle}) {
    const auto lines_of = [kind](const MeshPtr& mesh) {
      const MeshElements elements(mesh);
      return LookOf(elements, elements.Inverted(elements.None(kind)), Matrix4()).lines.size();
    };
    EXPECT_EQ(lines_of(MakeBox({10, 20, 30})), 12U);   // The sharp edges.
    EXPECT_EQ(lines_of(MakeSphere(10, 60, 30)), 12U);  // Those of a box around it.
  }
}

TEST(MeshEditTest, TrianglesAreShownWithTheirBorder) {
  const MeshElements elements(MakeBox({10, 20, 30}));
  ElementSet set = elements.None(ElementKind::kTriangle);
  EXPECT_TRUE(LookOf(elements, set, Matrix4()).facets.empty());
  set.Set(0, true);
  set.Set(1, true);
  const ElementLook look = LookOf(elements, set, Matrix4::Translation({100, 0, 0}));
  EXPECT_EQ(look.facets.size(), 2U);
  EXPECT_EQ(look.lines.size(), 4U);
  EXPECT_TRUE(look.points.empty());
  EXPECT_GT(look.facets[0][0].x, 50);
  EXPECT_EQ(LookOf(elements, elements.Converted(set, ElementKind::kEdge), Matrix4()).lines.size(),
            5U);
  EXPECT_EQ(
      LookOf(elements, elements.Converted(set, ElementKind::kVertex), Matrix4()).points.size(), 4U);
  const ElementLook shell =
      LookOf(elements, elements.Converted(set, ElementKind::kShell), Matrix4());
  EXPECT_EQ(shell.facets.size(), 12U);
  EXPECT_EQ(shell.lines.size(), 12U);
}

}  // namespace
}  // namespace mulciber
