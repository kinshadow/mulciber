#include "core/document/balance.h"

#include <gtest/gtest.h>

#include <memory>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

Object MakeObject(MeshPtr mesh) {
  Object object;
  object.parts.emplace_back().mesh = std::move(mesh);
  return object;
}

std::optional<Balance> BalanceOf(const Object& object, const Matrix4& world, double ground = 0) {
  SolidProgress progress;
  return FindBalance(object, world, ground, progress);
}

TEST(BalanceTest, ABoxFallsWhenItsMiddleIsOverTheEdge) {
  const auto balance = BalanceOf(MakeObject(MakeBox({10, 20, 5})), Matrix4::Translation({3, 4, 0}));
  ASSERT_TRUE(balance);
  EXPECT_NEAR(balance->center.x, 3, 1e-6);
  EXPECT_NEAR(balance->center.y, 4, 1e-6);
  EXPECT_NEAR(balance->center.z, 2.5, 1e-6);
  EXPECT_TRUE(balance->is_on_ground);
  EXPECT_FALSE(balance->falls());
  EXPECT_EQ(balance->base.size(), 4U);
  EXPECT_NEAR(balance->lean_degrees, 63.435, 0.01);
}

TEST(BalanceTest, SomethingOnAnEdgeOrATipFalls) {
  const Object box = MakeObject(MakeBox({10, 10, 10}));
  // On an edge, but a little beside the balance.
  Matrix4 turned = RotationAround(Axis::kY, 40, {});
  turned = Matrix4::Translation({0, 0, -box.parts[0].mesh->BoundsAfter(turned).minimum.z}) * turned;
  auto balance = BalanceOf(box, turned);
  ASSERT_TRUE(balance);
  EXPECT_TRUE(balance->falls());

  const Object cone = MakeObject(
      MakePrimitive({.shape = PrimitiveShape::kCone, .size = {10, 10, 20}, .sides = 64}));
  EXPECT_FALSE(BalanceOf(cone, {})->falls());
  EXPECT_NEAR(BalanceOf(cone, {})->center.z, 5, 0.1);
  Matrix4 on_its_tip = RotationAround(Axis::kX, 180, {});
  on_its_tip = Matrix4::Translation({0, 0, 20}) * on_its_tip;
  balance = BalanceOf(cone, on_its_tip);
  ASSERT_TRUE(balance);
  EXPECT_LT(balance->lean_degrees, 0.2);
}

TEST(BalanceTest, HolesTakeWeightAway) {
  // A lamp: a long arm on a small foot. What is cut out of the arm brings it back over the foot.
  Object object = MakeObject(MakeBox({10, 10, 10}));
  Part& arm = object.parts.emplace_back();
  arm.mesh = MakeBox({40, 10, 5});
  arm.transform = Matrix4::Translation({15, 0, 10});
  auto balance = BalanceOf(object, {});
  ASSERT_TRUE(balance);
  EXPECT_NEAR(balance->center.x, 10, 1e-4);
  EXPECT_TRUE(balance->falls());
  Part& hole = object.parts.emplace_back();
  hole.role = PartRole::kNegative;
  hole.mesh = MakeBox({28, 8, 10});
  hole.transform = Matrix4::Translation({20, 0, 8});
  balance = BalanceOf(object, {});
  ASSERT_TRUE(balance);
  EXPECT_FALSE(balance->falls());
}

TEST(BalanceTest, OnlyWhatStandsOnTheGroundCanFall) {
  const Object box = MakeObject(MakeBox({10, 10, 10}));
  auto balance = BalanceOf(box, Matrix4::Translation({0, 0, 1}));
  ASSERT_TRUE(balance);
  EXPECT_FALSE(balance->is_on_ground);
  EXPECT_FALSE(balance->falls());
  EXPECT_TRUE(BalanceOf(box, Matrix4::Translation({0, 0, 1}), 1)->is_on_ground);
}

TEST(BalanceTest, AnOpenSurfaceHasNoWeight) {
  const MeshPtr cube = MakeBox({10, 10, 10});
  std::vector<Triangle> triangles(cube->triangles().begin(), cube->triangles().end());
  triangles.pop_back();
  const Object open = MakeObject(std::get<MeshPtr>(Mesh::Create(
      std::vector<Vec3f>(cube->vertices().begin(), cube->vertices().end()), triangles)));
  EXPECT_FALSE(BalanceOf(open, {}));
  Object nothing = MakeObject(cube);
  nothing.parts[0].role = PartRole::kNegative;
  EXPECT_FALSE(BalanceOf(nothing, {}));
}

}  // namespace
}  // namespace mulciber
