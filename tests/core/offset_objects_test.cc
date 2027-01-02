#include "core/document/offset_objects.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cstdint>
#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/geometry/surface_finder.h"

namespace mulciber {
namespace {

constexpr ObjectId kPeg{1};
constexpr ObjectId kOther{2};

Part MakePart(const MeshPtr& mesh, const Vec3d& place = {}) {
  Part part;
  part.mesh = mesh;
  part.transform = Matrix4::Translation(place);
  return part;
}

Object MakeObject(ObjectId id, std::vector<Part> parts) {
  return {id, "Object", std::move(parts), {{0, Matrix4()}}};
}

std::variant<OffsetObjectsResult, ObjectChangeError> Offset(const Scene& scene,
                                                            double distance_mm) {
  SolidProgress progress;
  MemoryBudget memory;
  return OffsetObjects(scene, {.objects = {kPeg}, .distance_mm = distance_mm}, progress, memory);
}

Vec3d SizeOf(const Object& object, const Matrix4& world = {}) {
  return ExactBounds(object, world).size();
}

TEST(OffsetObjectsTest, ChangesTheChosenObjectsByTheSameDistanceInTheWorld) {
  const MeshPtr box = MakeBox({10, 10, 10});
  Scene scene;
  scene.objects = {MakeObject(kPeg, {MakePart(box), MakePart(box, {30, 0, 0})}),
                   MakeObject(kOther, {MakePart(box)})};
  Matrix4 wide;
  wide.at(0, 0) = 3;
  scene.objects[0].instances[0].transform = wide;
  const auto run = Offset(scene, 0.25);
  const auto& result = std::get<OffsetObjectsResult>(run);
  EXPECT_TRUE(result.is_changed);
  EXPECT_FALSE(result.has_cut_holes);
  EXPECT_LT(result.most_off_mm, 1e-5);
  const Object& peg = result.scene.objects[0];
  EXPECT_EQ(peg.parts[0].mesh, peg.parts[1].mesh);
  const Vec3d size = SizeOf(peg, peg.instances[0].transform);
  EXPECT_NEAR(size.x, 3 * 40 + 0.5, 1e-4);
  EXPECT_NEAR(size.y, 10.5, 1e-4);
  EXPECT_NEAR(size.z, 10.5, 1e-4);
  // It stands on the plate, as before.
  EXPECT_NEAR(ExactBounds(peg, peg.instances[0].transform).minimum.z, 0, 1e-5);
  EXPECT_EQ(result.scene.objects[1], scene.objects[1]);
}

TEST(OffsetObjectsTest, HolesAreCutAndModifiersStay) {
  const MeshPtr rod = MakeBox({4, 4, 30});
  Scene scene;
  scene.objects = {MakeObject(
      kPeg, {MakePart(MakeBox({20, 20, 10})), MakePart(rod, {0, 0, -10}), MakePart(rod)})};
  scene.objects[0].parts[1].role = PartRole::kNegative;
  scene.objects[0].parts[2].role = PartRole::kModifier;
  const auto run = Offset(scene, 0.5);
  const auto& result = std::get<OffsetObjectsResult>(run);
  EXPECT_TRUE(result.has_cut_holes);
  const std::vector<Part>& parts = result.scene.objects[0].parts;
  ASSERT_EQ(parts.size(), 2);
  EXPECT_EQ(parts[1], scene.objects[0].parts[2]);
  ASSERT_TRUE(CheckMesh(*parts[0].mesh).is_solid());
  // From the middle of the hole, which goes through, to its wall.
  EXPECT_NEAR(SurfaceFinder(*parts[0].mesh).NearestTo({0, 0, 5}).distance, 1.5, 1e-4);
}

TEST(OffsetObjectsTest, KeepsColorsAndPainting) {
  Scene scene;
  scene.objects = {MakeObject(kPeg, {MakePart(MakeBox({10, 10, 10}))})};
  Part& part = scene.objects[0].parts[0];
  part.primitive = Primitive{};
  SurfaceColors colors;
  colors.painted = {{4, 1, 0}};
  colors.paint_text = "4";
  part.surface = std::make_shared<const SurfaceColors>(colors);
  const auto run = Offset(scene, -1);
  const Part& now = std::get<OffsetObjectsResult>(run).scene.objects[0].parts[0];
  EXPECT_FALSE(now.primitive);
  EXPECT_EQ(now.surface, part.surface);

  // Two boxes that grow together. One side of the first is painted.
  const MeshPtr box = MakeBox({10, 10, 10});
  std::vector<Vec3f> vertices(box->vertices().begin(), box->vertices().end());
  std::vector<Triangle> triangles(box->triangles().begin(), box->triangles().end());
  const auto count = static_cast<std::uint32_t>(vertices.size());
  for (const Vec3f& vertex : box->vertices()) {
    vertices.push_back(ToFloat(ToDouble(vertex) + Vec3d{11, 0, 0}));
  }
  for (const Triangle& t : box->triangles()) {
    triangles.push_back({t[0] + count, t[1] + count, t[2] + count});
  }
  part.mesh = std::get<MeshPtr>(Mesh::Create(std::move(vertices), std::move(triangles)));
  const auto joined = Offset(scene, 1);
  const Part& both = std::get<OffsetObjectsResult>(joined).scene.objects[0].parts[0];
  ASSERT_TRUE(CheckMesh(*both.mesh).is_solid());
  ASSERT_TRUE(both.surface);
  ASSERT_FALSE(both.surface->painted.empty());
  const auto normal = [](const Mesh& mesh, const Triangle& t) {
    const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
    return Normalized(
        Cross(ToDouble(mesh.vertices()[t[1]]) - a, ToDouble(mesh.vertices()[t[2]]) - a));
  };
  for (const auto& painted : both.surface->painted) {
    EXPECT_GT(Dot(normal(*both.mesh, both.mesh->triangles()[painted.triangle]),
                  normal(*box, box->triangles()[4])),
              0.99);
  }
}

TEST(OffsetObjectsTest, SaysWhyItCannotBeDone) {
  const MeshPtr box = MakeBox({10, 10, 10});
  Scene scene;
  scene.objects = {MakeObject(kPeg, {MakePart(box)})};
  EXPECT_EQ(std::get<ObjectChangeError>(Offset(scene, -6)), ObjectChangeError::kNothingLeft);
  std::vector<Triangle> triangles(box->triangles().begin(), box->triangles().end());
  triangles.pop_back();
  scene.objects[0].parts[0].mesh = std::get<MeshPtr>(
      Mesh::Create({box->vertices().begin(), box->vertices().end()}, std::move(triangles)));
  EXPECT_EQ(std::get<ObjectChangeError>(Offset(scene, 1)), ObjectChangeError::kNotSolid);
  SolidProgress progress;
  progress.Cancel();
  MemoryBudget memory;
  scene.objects[0].parts[0].mesh = box;
  const auto run = OffsetObjects(scene, {.objects = {kPeg}, .distance_mm = 1}, progress, memory);
  EXPECT_EQ(std::get<ObjectChangeError>(run), ObjectChangeError::kCanceled);
}

}  // namespace
}  // namespace mulciber
