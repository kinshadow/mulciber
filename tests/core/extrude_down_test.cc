#include "core/geometry/extrude_down.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <numbers>
#include <utility>
#include <variant>

#include "core/document/arrange.h"
#include "core/document/extrude_objects.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "mesh_shapes.h"

namespace mulciber {
namespace {

using Kind = ExtrudedDown::Kind;

ExtrudedDown Extrude(const MeshPtr& mesh, double height, const Matrix4& world = {},
                     double ground = 0) {
  SolidProgress progress;
  auto run = ExtrudeDown(mesh, world, height, ground, progress);
  EXPECT_TRUE(std::holds_alternative<ExtrudedDown>(run));
  return std::get<ExtrudedDown>(std::move(run));
}

// From 0 to 20, and as wide.
MeshPtr Ball() {
  const MeshPtr ball = MakeSphere(10, 64, 32);
  Shape shape{{ball->vertices().begin(), ball->vertices().end()},
              {ball->triangles().begin(), ball->triangles().end()}};
  for (Vec3f& vertex : shape.vertices) {
    vertex.z -= static_cast<float>(ball->bounds().minimum.z);
  }
  return shape.ToMesh();
}

TEST(ExtrudeDownTest, PutsTheUpperPartOnStraightSides) {
  const MeshPtr ball = Ball();
  const ExtrudedDown half = Extrude(ball, 10);
  ASSERT_EQ(half.kind, Kind::kChanged);
  const Mesh& mesh = *half.mesh.mesh;
  EXPECT_TRUE(CheckMesh(mesh).is_solid());
  EXPECT_NEAR(mesh.bounds().minimum.z, 0, 1e-5);
  EXPECT_NEAR(mesh.bounds().maximum.z, ball->bounds().maximum.z, 1e-5);
  constexpr double kPi = std::numbers::pi;
  EXPECT_NEAR(VolumeOf(mesh), 2.0 / 3 * kPi * 1000 + kPi * 100 * 10, 30);
  // It knows where the triangles above came from.
  ASSERT_EQ(half.mesh.origins.size(), mesh.triangles().size());
  std::size_t old = 0;
  for (std::size_t i = 0; i < half.mesh.origins.size(); ++i) {
    const auto lowest = std::ranges::min(mesh.triangles()[i], {},
                                         [&](std::uint32_t c) { return mesh.vertices()[c].z; });
    if (half.mesh.origins[i].mesh == 0) {
      ++old;
      EXPECT_GT(mesh.vertices()[lowest].z, 9.99);
      EXPECT_LT(half.mesh.origins[i].triangle, ball->triangles().size());
    } else {
      EXPECT_NEAR(mesh.vertices()[lowest].z, 0, 1e-5);
    }
  }
  EXPECT_GT(old, ball->triangles().size() / 3);
}

TEST(ExtrudeDownTest, WorksInAnyPlacement) {
  const Matrix4 turned = Matrix4::Translation({30, -5, 40}) * RotationAround(Axis::kX, 40, {}) *
                         RotationAround(Axis::kY, 25, {}) * ScalingAround({2, -1, 1.5}, {});
  const MeshPtr box = MakeBox({10, 20, 30});
  const Bounds before = box->bounds().Transformed(turned);
  const double height = (before.minimum.z + before.maximum.z) / 2;
  const ExtrudedDown result = Extrude(box, height, turned, 3);
  ASSERT_EQ(result.kind, Kind::kChanged);
  EXPECT_TRUE(CheckMesh(*result.mesh.mesh).is_solid());
  // It faces out as before.
  EXPECT_GT(VolumeOf(*result.mesh.mesh) * VolumeOf(*box), 0);
  double lowest = 1e9;
  for (const Vec3f& vertex : result.mesh.mesh->vertices()) {
    const double z = turned.TransformPoint(ToDouble(vertex)).z;
    lowest = std::min(lowest, z);
    // Nothing is between the height and the ground except for the walls.
    EXPECT_TRUE(z < 3.001 || z > height - 0.001) << z;
  }
  EXPECT_NEAR(lowest, 3, 1e-4);
}

TEST(ExtrudeDownTest, FacesAtJustThisHeightBelongToTheOutline) {
  // A table on one leg becomes a block.
  SolidProgress progress;
  const MeshPtr top = BoxShape({0, 0, 20}, {40, 40, 25}).ToMesh();
  const MeshPtr leg = BoxShape({15, 15, 0}, {25, 25, 22}).ToMesh();
  auto table = CombineGroups({{.added = {{top, {}}, {leg, {}}}, .removed = {}}},
                             BooleanOperation::kMerge, progress);
  const ExtrudedDown block = Extrude(std::get<SolidMesh>(table).mesh, 20);
  ASSERT_EQ(block.kind, Kind::kChanged);
  EXPECT_NEAR(VolumeOf(*block.mesh.mesh), 40 * 40 * 25, 0.1);
  EXPECT_TRUE(CheckMesh(*block.mesh.mesh).is_solid());
  // The top alone, which is in the air.
  const ExtrudedDown alone = Extrude(top, 20);
  ASSERT_EQ(alone.kind, Kind::kChanged);
  EXPECT_NEAR(VolumeOf(*alone.mesh.mesh), 40 * 40 * 25, 0.1);
  EXPECT_TRUE(CheckMesh(*alone.mesh.mesh).is_solid());
}

TEST(ExtrudeDownTest, AreasThatTouchAtACornerStaySolid) {
  Shape shape = BoxShape({0, 0, 5}, {10, 10, 15});
  shape.Add(BoxShape({10, 10, 5}, {20, 20, 15}));
  const ExtrudedDown apart = Extrude(shape.ToMesh(), 5);
  ASSERT_EQ(apart.kind, Kind::kChanged);
  EXPECT_NEAR(VolumeOf(*apart.mesh.mesh), 2 * 100 * 15, 0.1);
  EXPECT_EQ(apart.mesh.mesh->vertices().size(), 16U + 8U);
}

TEST(ExtrudeDownTest, SaysWhatIsAboveOrBelow) {
  const MeshPtr box = BoxShape({0, 0, 5}, {10, 10, 15}).ToMesh();
  EXPECT_EQ(Extrude(box, 4).kind, Kind::kSame);
  EXPECT_EQ(Extrude(box, 15).kind, Kind::kGone);
  EXPECT_EQ(Extrude(box, 20).kind, Kind::kGone);
  // Down to the ground, there is only something to cut.
  const ExtrudedDown cut = Extrude(box, 8, {}, 8);
  EXPECT_NEAR(VolumeOf(*cut.mesh.mesh), 700, 0.01);
  Shape open = BoxShape({0, 0, 5}, {10, 10, 15});
  open.triangles.pop_back();
  SolidProgress progress;
  const auto run = ExtrudeDown(open.ToMesh(), {}, 8, 0, progress);
  EXPECT_EQ(std::get<SolidError>(run).kind, SolidError::Kind::kNotSolid);
}

Part MakePart(const MeshPtr& mesh, PartRole role) {
  Part part;
  part.mesh = mesh;
  part.role = role;
  return part;
}

std::variant<ChangedObjects, ObjectChangeError> Extrude(const Scene& scene,
                                                        const ExtrudeRequest& request) {
  SolidProgress progress;
  return ExtrudeObjectsDown(scene, request, progress);
}

TEST(ExtrudeObjectsTest, HolesGoDownTooAndModifiersStay) {
  constexpr ObjectId kId{1};
  const MeshPtr low = BoxShape({2, 2, 2}, {4, 4, 6}).ToMesh();
  Scene scene;
  Object object{kId, "Object", {}, {{0, Matrix4()}, {0, Matrix4::Translation({50, 0, 0})}}};
  object.parts = {MakePart(Ball(), PartRole::kNormal),
                  MakePart(BoxShape({-2, -2, 8}, {2, 2, 30}).ToMesh(), PartRole::kNegative),
                  MakePart(low, PartRole::kNegative), MakePart(low, PartRole::kModifier)};
  SurfaceColors colors;
  const auto last = static_cast<std::uint32_t>(object.parts[0].mesh->triangles().size() - 1);
  colors.painted = {{0, 1, 0}, {last, 1, 0}};
  colors.paint_text = "8";
  object.parts[0].surface = std::make_shared<const SurfaceColors>(colors);
  object.parts[0].primitive = Primitive{};
  scene.objects = {object};
  const auto run = Extrude(scene, {.copies = {{kId, 1}}, .height_mm = 10});
  const auto& result = std::get<ChangedObjects>(run);
  EXPECT_TRUE(result.is_changed);
  const Object& now = result.scene.objects[0];
  ASSERT_EQ(now.parts.size(), 3U);
  EXPECT_NEAR(now.parts[0].mesh->bounds().minimum.z, 0, 1e-5);
  EXPECT_FALSE(now.parts[0].primitive);
  // One of the two painted triangles was at the bottom.
  ASSERT_TRUE(now.parts[0].surface);
  EXPECT_EQ(now.parts[0].surface->painted.size(), 1U);
  EXPECT_EQ(now.parts[1].role, PartRole::kNegative);
  EXPECT_NEAR(now.parts[1].mesh->bounds().minimum.z, 0, 1e-5);
  EXPECT_EQ(now.parts[2].role, PartRole::kModifier);
  EXPECT_EQ(now.instances, object.instances);
}

TEST(ExtrudeObjectsTest, SaysWhyItEnded) {
  constexpr ObjectId kId{1};
  Scene scene;
  scene.objects = {Object{kId, "Object", {MakePart(Ball(), PartRole::kNormal)}, {{0, Matrix4()}}}};
  EXPECT_EQ(std::get<ObjectChangeError>(Extrude(scene, {.copies = {{kId, 0}}, .height_mm = 30})),
            ObjectChangeError::kNothingLeft);
  const auto same = Extrude(scene, {.copies = {{kId, 0}}, .height_mm = -1, .ground_mm = -2});
  EXPECT_FALSE(std::get<ChangedObjects>(same).is_changed);
  EXPECT_EQ(std::get<ChangedObjects>(same).scene, scene);
  EXPECT_FALSE(std::get<ChangedObjects>(Extrude(scene, {.copies = {}, .height_mm = 5})).is_changed);
}

}  // namespace
}  // namespace mulciber
