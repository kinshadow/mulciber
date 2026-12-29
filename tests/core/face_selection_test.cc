#include "core/document/face_selection.h"

#include <gtest/gtest.h>

#include <cstdint>
#include <variant>
#include <vector>

#include "core/geometry/mesh_features.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

constexpr ObjectId kId{1};
constexpr PartPlace kFirst{kId, 0};
constexpr PartPlace kSecond{kId, 1};
constexpr Color kRed{255, 0, 0, 255};

// Two copies, the first of them twice as large.
Scene BoxScene() {
  Scene scene;
  Part box;
  box.mesh = MakeBox({10, 20, 30});
  Matrix4 twice;
  for (std::size_t i = 0; i < 3; ++i) {
    twice.at(i, i) = 2;
  }
  scene.objects = {
      Object{kId, "Box", {box, box}, {{0, twice}, {0, Matrix4::Translation({90, 0, 0})}}}};
  return scene;
}

std::vector<std::uint32_t> AreaOf(const MeshPtr& mesh, std::size_t triangle, double degrees) {
  return MeshFeatures(mesh).AreaAt(triangle, Matrix4(), degrees).triangles;
}

TEST(FaceSelectionTest, FlatAreasEndAtEdgesAndSmoothOnesAtTheAngle) {
  const MeshPtr box = MakeBox({10, 20, 30});
  EXPECT_EQ(AreaOf(box, 0, 0).size(), 2U);
  EXPECT_EQ(AreaOf(box, 0, 89).size(), 2U);
  EXPECT_EQ(AreaOf(box, 0, 91).size(), 12U);
  // The wall of a cylinder bends by 10 degrees from one side to the next.
  Primitive cylinder = DefaultPrimitive(PrimitiveShape::kCylinder);
  cylinder.sides = 36;
  const MeshPtr mesh = MakePrimitive(cylinder);
  std::vector<std::size_t> sizes;
  for (std::size_t i = 0; i < mesh->triangles().size(); ++i) {
    if (AreaOf(mesh, i, 0).size() == 2) {  // On the wall, rather than an end.
      EXPECT_EQ(AreaOf(mesh, i, 9).size(), 2U);
      EXPECT_EQ(AreaOf(mesh, i, 11).size(), 72U);
      sizes.push_back(i);
    }
  }
  EXPECT_EQ(sizes.size(), 72U);
}

TEST(FaceSelectionTest, TogglingAddsAndTakesAway) {
  const Scene scene = BoxScene();
  FaceSelection selection;
  const std::vector<std::uint32_t> first = {0, 1};
  const std::vector<std::uint32_t> more = {1, 2, 5};
  selection.Toggle(scene, kFirst, first);
  selection.Toggle(scene, kFirst, more);  // Not all of it is selected, so it is added.
  EXPECT_EQ(selection.count(), 4U);
  EXPECT_TRUE(selection.Contains(kFirst, 5));
  EXPECT_FALSE(selection.Contains(kSecond, 5));
  selection.Toggle(scene, kSecond, first);
  EXPECT_EQ(selection.count(), 6U);
  selection.Toggle(scene, kFirst, more);
  EXPECT_EQ(selection.count(), 3U);
  EXPECT_FALSE(selection.Contains(kFirst, 1));
  selection.Toggle(scene, kFirst, std::vector<std::uint32_t>{0});
  selection.Toggle(scene, kSecond, first);
  EXPECT_TRUE(selection.empty());
  // What isn't there can't be selected.
  selection.Toggle(scene, kFirst, std::vector<std::uint32_t>{3, 12});
  selection.Toggle(scene, {kId, 2}, first);
  selection.Toggle(scene, {ObjectId{7}, 0}, first);
  selection.Toggle(scene, kFirst, {});
  EXPECT_TRUE(selection.empty());
}

TEST(FaceSelectionTest, MeasuresOneCopyAndShowsAllThatAreVisible) {
  const Scene scene = BoxScene();
  const MeshPtr& mesh = scene.objects[0].parts[0].mesh;
  FaceSelection selection;
  selection.Toggle(scene, kFirst, AreaOf(mesh, 0, 180));
  EXPECT_NEAR(selection.Area(scene), 4 * 2 * (200 + 300 + 600), 1e-6);
  EXPECT_EQ(selection.Facets(scene, {}).size(), 24U);
  EXPECT_EQ(selection.Facets(scene, {{kId, 0}}).size(), 12U);
}

TEST(FaceSelectionTest, TheBorderIsAroundARegionAndNotBetweenItsTriangles) {
  const Scene scene = BoxScene();
  const MeshPtr& mesh = scene.objects[0].parts[0].mesh;
  FaceSelection selection;
  selection.Toggle(scene, kFirst, AreaOf(mesh, 0, 0));
  EXPECT_EQ(selection.Border(scene, {}).size(), 8U);
  EXPECT_EQ(selection.Border(scene, {{kId, 0}}).size(), 4U);
  selection.Clear();
  selection.Toggle(scene, kFirst, AreaOf(mesh, 0, 180));
  EXPECT_TRUE(selection.Border(scene, {}).empty());

  // The same without shared vertices, as from some files.
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  for (const Triangle& triangle : mesh->triangles()) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (const std::uint32_t corner : triangle) {
      vertices.push_back(mesh->vertices()[corner]);
    }
    triangles.push_back({first, first + 1, first + 2});
  }
  Scene loose = scene;
  const auto made = Mesh::Create(vertices, triangles);
  loose.objects[0].parts[0].mesh = std::get<MeshPtr>(made);
  selection.Clear();
  selection.Toggle(loose, kFirst, AreaOf(mesh, 0, 0));
  EXPECT_EQ(selection.Border(loose, {{kId, 0}}).size(), 4U);
}

TEST(FaceSelectionTest, StaysWhileTheSurfaceIsTheSame) {
  Scene scene = BoxScene();
  FaceSelection selection;
  const std::vector<std::uint32_t> faces = {0, 1};
  selection.Toggle(scene, kFirst, faces);
  selection.Toggle(scene, kSecond, faces);
  const Scene red = selection.Colored(scene, kRed);
  EXPECT_NE(red, scene);
  EXPECT_FALSE(selection.KeepOnly(red));
  for (std::size_t part = 0; part < 2; ++part) {
    EXPECT_EQ(ColorAt(red, {kId, 1}, part, 1, {}), ColorChoice(kRed));
    EXPECT_EQ(ColorAt(red, {kId, 1}, part, 2, {}), ColorChoice(NoColor{}));
  }
  EXPECT_EQ(selection.Colored(red, NoColor{}), scene);
  scene.objects[0].parts[0].mesh = MakeBox({1, 1, 1});
  EXPECT_TRUE(selection.KeepOnly(scene));
  EXPECT_EQ(selection.count(), 2U);
  EXPECT_TRUE(selection.KeepOnly(Scene()));
  EXPECT_TRUE(selection.empty());
}

}  // namespace
}  // namespace mulciber
