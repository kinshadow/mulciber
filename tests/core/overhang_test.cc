#include "core/document/overhang.h"

#include <gtest/gtest.h>

#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/printed_surface.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

Object MakeObject(MeshPtr mesh) {
  Object object;
  object.parts.emplace_back().mesh = std::move(mesh);
  return object;
}

Overhangs OverhangsOf(const Object& object, const Matrix4& world, double ground = 0) {
  SolidProgress progress;
  return FindOverhangs(object, world, ground, progress).value_or(Overhangs());
}

Matrix4 Turned(double degrees) { return RotationAround(Axis::kX, degrees, {}); }

TEST(OverhangTest, WhatLiesOnTheGroundIsNone) {
  const Object box = MakeObject(MakeBox({10, 20, 5}));
  EXPECT_EQ(OverhangsOf(box, {}).AreaFlatterThan(90), 0);
  EXPECT_NEAR(OverhangsOf(box, Matrix4::Translation({0, 0, 1})).AreaFlatterThan(30), 200, 1e-3);
  EXPECT_EQ(OverhangsOf(box, Matrix4::Translation({0, 0, 1}), 1).AreaFlatterThan(90), 0);
}

TEST(OverhangTest, CountsOnlyWhatIsFlatterThanTheAngle) {
  const Object box = MakeObject(MakeBox({10, 20, 5}));
  // The bottom then leans by 30°, and a side of 10 × 5 by 60°.
  const Overhangs found = OverhangsOf(box, Matrix4::Translation({0, 0, 50}) * Turned(30));
  EXPECT_NEAR(found.AreaFlatterThan(29.9), 0, 1e-6);
  EXPECT_NEAR(found.AreaFlatterThan(30), 0, 1e-6);
  EXPECT_NEAR(found.AreaFlatterThan(30.1), 200, 1e-3);
  EXPECT_NEAR(found.AreaFlatterThan(60), 200, 1e-3);
  EXPECT_NEAR(found.AreaFlatterThan(60.1), 250, 1e-3);
}

TEST(OverhangTest, TheRoofOfAHoleIsOne) {
  Object object = MakeObject(MakeBox({20, 20, 20}));
  Part& hole = object.parts.emplace_back();
  hole.mesh = MakeBox({10, 40, 10});
  hole.role = PartRole::kNegative;
  hole.transform = Matrix4::Translation({0, 0, 5});
  EXPECT_NEAR(OverhangsOf(object, {}).AreaFlatterThan(45), 200, 1e-2);
}

TEST(OverhangTest, AMirroredObjectHasTheSame) {
  Matrix4 mirror;
  mirror.at(0, 0) = -1;
  const Object box = MakeObject(MakeBox({10, 20, 5}));
  EXPECT_NEAR(OverhangsOf(box, Matrix4::Translation({0, 0, 1}) * mirror).AreaFlatterThan(30), 200,
              1e-3);
}

TEST(OverhangTest, KnowsWhichSideOfAMeshIsOutside) {
  const MeshPtr box = MakeBox({10, 20, 5});
  EXPECT_FALSE(IsInsideOut(*box));
  std::vector<Triangle> turned(box->triangles().begin(), box->triangles().end());
  for (Triangle& triangle : turned) {
    std::swap(triangle[1], triangle[2]);
  }
  const std::vector<Vec3f> vertices(box->vertices().begin(), box->vertices().end());
  const auto created = Mesh::Create(vertices, turned);
  const auto* const inside_out = std::get_if<MeshPtr>(&created);
  ASSERT_NE(inside_out, nullptr);
  EXPECT_TRUE(IsInsideOut(**inside_out));
}

}  // namespace
}  // namespace mulciber
