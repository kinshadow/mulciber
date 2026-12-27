#include "core/geometry/screw_hole.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/combine.h"
#include "core/document/part_edit.h"
#include "core/document/screw_place.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

const ScrewSize& Size(std::string_view name) {
  return *std::ranges::find(ScrewSizes(), name, &ScrewSize::name);
}

double Volume(const Mesh& mesh) {
  double volume = 0;
  for (const Triangle& triangle : mesh.triangles()) {
    const Vec3d a = ToDouble(mesh.vertices()[triangle[0]]);
    const Vec3d b = ToDouble(mesh.vertices()[triangle[1]]);
    const Vec3d c = ToDouble(mesh.vertices()[triangle[2]]);
    volume += Dot(a, Cross(b, c)) / 6;
  }
  return volume;
}

double Disk(double width) { return std::numbers::pi * width * width / 4; }

Scene SceneOf(MeshPtr mesh, const Matrix4& transform = {}) {
  Part part;
  part.mesh = std::move(mesh);
  Scene scene;
  scene.objects = {{ObjectId{1}, "Object", {std::move(part)}, {{0, transform}}}};
  return scene;
}
constexpr InstanceId kCopy{ObjectId{1}, 0};

TEST(ScrewHoleTest, EverySizeAndKindGivesASolid) {
  for (const ScrewSize& size : ScrewSizes()) {
    for (int kind = 0; kind < kScrewHoleKindCount; ++kind) {
      for (const double depth : {0.5, 2.0, 30.0}) {
        ScrewHole hole = UsualHole(static_cast<ScrewHoleKind>(kind), size);
        hole.depth = depth;
        EXPECT_EQ(hole, Corrected(hole)) << size.name;
        const MeshPtr mesh = MakeScrewHole(hole);
        EXPECT_TRUE(CheckMesh(*mesh).is_solid()) << size.name << " " << kind << " " << depth;
        EXPECT_GT(Volume(*mesh), 0);
      }
    }
  }
}

TEST(ScrewHoleTest, SizesFitTheirScrews) {
  for (const ScrewSize& size : ScrewSizes()) {
    EXPECT_GT(size.clearance, size.nominal) << size.name;
    EXPECT_LT(size.clearance, size.nominal * 1.25) << size.name;
    EXPECT_GT(size.head_width, size.clearance) << size.name;
    EXPECT_GT(size.flat_head_width, size.head_width) << size.name;
    EXPECT_GT(size.nut_width, size.clearance) << size.name;
  }
  EXPECT_DOUBLE_EQ(UsualHole(ScrewHoleKind::kPlain, Size("M3")).width, 3.4);
  EXPECT_NEAR(UsualHole(ScrewHoleKind::kPlain, Size("1/4\"")).width, 7.14, 0.01);
}

TEST(ScrewHoleTest, HasTheVolumeOfItsShapes) {
  ScrewHole hole{.width = 4, .head_width = 8, .head_depth = 3, .allowance = 0, .depth = 10};
  // The part above the face is as wide as the opening.
  const auto expect = [&](ScrewHoleKind kind, double volume) {
    hole.kind = kind;
    EXPECT_NEAR(Volume(*MakeScrewHole(hole)), volume, volume * 0.002) << static_cast<int>(kind);
  };
  expect(ScrewHoleKind::kPlain, Disk(4) * (10 + kAboveFaceMm));
  expect(ScrewHoleKind::kInsert, Disk(4) * (10 + kAboveFaceMm));
  expect(ScrewHoleKind::kCounterbored, Disk(4) * 7 + Disk(8) * (3 + kAboveFaceMm));
  // The cone goes from 8 mm to 4 mm in 2 mm.
  expect(ScrewHoleKind::kCountersunk,
         Disk(4) * 8 + std::numbers::pi * 2 / 3 * (16 + 8 + 4) + Disk(8) * kAboveFaceMm);
  const double hexagon = 8 * 8 * std::numbers::sqrt3 / 2;
  expect(ScrewHoleKind::kNut, Disk(4) * 7 + hexagon * (3 + kAboveFaceMm));
}

TEST(ScrewHoleTest, TheAllowanceIsAddedToTheWidth) {
  const ScrewHole hole{.width = 3.4, .allowance = 0.3, .depth = 5};
  double narrowest = 100;
  const MeshPtr mesh = MakeScrewHole(hole);
  // Also in the middle of the flat sides that stand for the circle.
  for (std::size_t i = 0; i < 59; ++i) {
    const Vec3d middle = (ToDouble(mesh->vertices()[i]) + ToDouble(mesh->vertices()[i + 1])) * 0.5;
    narrowest = std::min(narrowest, 2 * std::hypot(middle.x, middle.y));
  }
  EXPECT_NEAR(narrowest, 3.7, 1e-5);
}

TEST(ScrewPlaceTest, AxesOnUprightFacesAreLevelAndUp) {
  const Matrix4 to_world = ScrewToWorld({{1, 2, 3}, {0, -1, 0}});
  const auto turned = [&](const Vec3d& direction, const Vec3d& expected) {
    EXPECT_LT(Length(to_world.TransformVector(direction) - expected), 1e-12);
  };
  turned({1, 0, 0}, {1, 0, 0});
  turned({0, 1, 0}, {0, 0, 1});
  turned({0, 0, 1}, {0, -1, 0});
  EXPECT_EQ(to_world.TransformPoint({}), (Vec3d{1, 2, 3}));
}

TEST(ScrewPlaceTest, GoesThroughTheWallOrThroughAll) {
  // A tube that lies along y, so that a hole from above meets two walls of 5 mm.
  const Matrix4 lying = RotationAround(Axis::kX, 90, {});
  const Scene scene =
      SceneOf(MakePrimitive(
                  {.shape = PrimitiveShape::kTube, .size = {40, 40, 60}, .wall = 5, .sides = 128}),
              lying);
  const ScrewHole hole{.width = 3, .allowance = 0};
  const auto depths = DepthsAt(scene, kCopy, {{0, -30, 20}, {0, 0, 1}}, hole);
  ASSERT_TRUE(depths);
  ASSERT_TRUE(depths->wall_mm);
  EXPECT_GT(*depths->wall_mm, 5);
  EXPECT_LT(*depths->wall_mm, 6.5);
  EXPECT_NEAR(depths->all_mm, 41, 0.1);
}

TEST(ScrewPlaceTest, StopsBeforeTheNextWallEvenIfThatIsNear) {
  // Two plates of 3 mm with 0.4 mm between them.
  Scene scene = SceneOf(MakeBox({20, 20, 3}));
  Part second = scene.objects[0].parts[0];
  second.transform = Matrix4::Translation({0, 0, 3.4});
  scene.objects[0].parts.push_back(second);
  const auto depths = DepthsAt(scene, kCopy, {{0, 0, 6.4}, {0, 0, 1}}, {});
  ASSERT_TRUE(depths && depths->wall_mm);
  EXPECT_NEAR(*depths->wall_mm, 3.2, 1e-4);

  // Parts that overlap are one wall.
  scene.objects[0].parts[1].transform = Matrix4::Translation({0, 0, 2});
  const auto both = DepthsAt(scene, kCopy, {{0, 0, 5}, {0, 0, 1}}, {});
  ASSERT_TRUE(both && both->wall_mm);
  EXPECT_NEAR(*both->wall_mm, 6, 1e-4);
}

TEST(ScrewPlaceTest, WorksAroundAHoleThatIsThere) {
  const Scene scene = SceneOf(MakePrimitive(
      {.shape = PrimitiveShape::kTube, .size = {30, 30, 8}, .wall = 13, .sides = 64}));
  const ScrewHole hole = UsualHole(ScrewHoleKind::kCountersunk, Size("M3"));
  const auto depths = DepthsAt(scene, kCopy, {{0, 0, 8}, {0, 0, 1}}, hole);
  ASSERT_TRUE(depths && depths->wall_mm);
  EXPECT_NEAR(*depths->wall_mm, 9, 1e-4);
}

TEST(ScrewPlaceTest, AnOpenSurfaceHasNoWall) {
  const MeshPtr box = MakeBox({20, 20, 10});
  std::vector<Triangle> open;
  for (const Triangle& triangle : box->triangles()) {
    if (std::ranges::any_of(triangle, [&](std::uint32_t i) { return box->vertices()[i].z > 0; })) {
      open.push_back(triangle);
    }
  }
  const Scene scene = SceneOf(std::get<MeshPtr>(
      Mesh::Create({box->vertices().begin(), box->vertices().end()}, std::move(open))));
  const auto depths = DepthsAt(scene, kCopy, {{0, 0, 10}, {0, 0, 1}}, {});
  ASSERT_TRUE(depths);
  EXPECT_FALSE(depths->wall_mm);
  EXPECT_NEAR(depths->all_mm, 11, 1e-4);
}

TEST(ScrewPlaceTest, CuttingItLeavesASolidOfTheRightVolume) {
  // Into the right side of a turned and mirrored box.
  const Matrix4 turned = RotationAround(Axis::kZ, 30, {}) * ScalingAround({-1, 1, 1}, {});
  const Scene scene = SceneOf(MakeBox({20, 20, 20}), turned);
  const Vec3d outward = RotationAround(Axis::kZ, 30, {}).TransformVector({1, 0, 0});
  const ScrewPlace place{outward * 10 + Vec3d{0, 0, 10}, outward};
  for (int kind = 0; kind < kScrewHoleKindCount; ++kind) {
    ScrewHole hole = UsualHole(static_cast<ScrewHoleKind>(kind), Size("M4"));
    const auto depths = DepthsAt(scene, kCopy, place, hole);
    ASSERT_TRUE(depths && depths->wall_mm);
    EXPECT_NEAR(*depths->wall_mm, 21, 1e-3);
    hole.depth = *depths->wall_mm;
    Part part;
    part.role = PartRole::kNegative;
    part.mesh = MakeScrewHole(hole);
    const auto with_hole = WithPartAdded(scene, kCopy, part, ScrewToWorld(place));
    ASSERT_TRUE(with_hole);
    SolidProgress progress;
    const auto result = CutHoles(*with_hole, {.objects = {kCopy.object}}, progress);
    ASSERT_TRUE(std::holds_alternative<CombineResult>(result));
    const Mesh& mesh = *std::get<CombineResult>(result).scene.objects[0].parts[0].mesh;
    EXPECT_TRUE(CheckMesh(mesh).is_solid());
    // What is above the face, and 1 mm behind the box, takes nothing away.
    const double opening = HasHead(hole.kind) ? hole.head_width : hole.width;
    const double face = hole.kind == ScrewHoleKind::kNut
                            ? std::pow(opening + hole.allowance, 2) * std::numbers::sqrt3 / 2
                            : Disk(opening + hole.allowance);
    const double removed = Volume(*part.mesh) - face * kAboveFaceMm - Disk(hole.width + 0.2);
    EXPECT_NEAR(std::abs(Volume(mesh)), 8000 - removed, 1) << kind;
  }
}

}  // namespace
}  // namespace mulciber
