#include "core/document/thin_walls.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <utility>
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

ThinWalls WallsOf(const Object& object, double limit, const Matrix4& world = {}) {
  SolidProgress progress;
  return FindThinWalls(object, world, limit, progress).value_or(ThinWalls());
}

TEST(ThinWallsTest, BothSidesOfAThinPlateAreMarkedAndItsEdgesAreNot) {
  const Object plate = MakeObject(MakeBox({20, 30, 0.5}));
  const ThinWalls found = WallsOf(plate, 0.8);
  EXPECT_NEAR(found.area_mm2, 2 * 20 * 30, 0.01);
  EXPECT_NEAR(found.thinnest_mm, 0.5, 1e-4);
  EXPECT_EQ(found.places.size(), 4U);
}

TEST(ThinWallsTest, AWallOfExactlyTheLimitIsNotThin) {
  const Object plate = MakeObject(MakeBox({20, 30, 0.8}));
  EXPECT_TRUE(WallsOf(plate, 0.8).places.empty());
  EXPECT_EQ(WallsOf(plate, 0.8).thinnest_mm, 0);
  EXPECT_FALSE(WallsOf(plate, 0.81).places.empty());
}

TEST(ThinWallsTest, AFlatSidedTubeHasTheWallThatWasChosen) {
  Primitive tube = DefaultPrimitive(PrimitiveShape::kTube);
  tube.wall = 2;
  const Object object = MakeObject(MakePrimitive(tube));
  EXPECT_TRUE(WallsOf(object, 2).places.empty());
  EXPECT_NEAR(WallsOf(object, 2.1).thinnest_mm, 2, 0.01);
}

TEST(ThinWallsTest, TheSizeOfTheObjectInTheWorldCounts) {
  const Object plate = MakeObject(MakeBox({20, 30, 2}));
  Matrix4 flatter;
  flatter.at(2, 2) = 0.25;
  EXPECT_TRUE(WallsOf(plate, 0.8).places.empty());
  EXPECT_NEAR(WallsOf(plate, 0.8, flatter).thinnest_mm, 0.5, 1e-4);
  flatter.at(2, 2) = -0.25;  // Mirrors it too.
  EXPECT_NEAR(WallsOf(plate, 0.8, flatter).area_mm2, 1200, 0.01);
  const Matrix4 turned = RotationAround(Axis::kX, 33, {}) * flatter;
  EXPECT_NEAR(WallsOf(plate, 0.8, turned).area_mm2, 1200, 0.01);
}

TEST(ThinWallsTest, OnlyTheThinPartOfALargeFaceIsMarked) {
  // A pocket from below leaves a roof of 0.5 mm in the middle of a thick block.
  Object block = MakeObject(MakeBox({40, 40, 10}));
  Part& pocket = block.parts.emplace_back();
  pocket.mesh = MakeBox({10, 10, 10});
  pocket.role = PartRole::kNegative;
  pocket.transform = Matrix4::Translation({0, 0, -0.5});
  const ThinWalls found = WallsOf(block, 0.8);
  EXPECT_NEAR(found.thinnest_mm, 0.5, 1e-4);
  EXPECT_NEAR(found.area_mm2, 200, 20);
  for (const Facet& facet : found.places) {
    for (const Vec3d& corner : facet) {
      EXPECT_LE(std::max(std::abs(corner.x), std::abs(corner.y)), 5.9);
    }
  }
}

TEST(ThinWallsTest, AThickObjectHasNone) {
  EXPECT_TRUE(WallsOf(MakeObject(MakeBox({20, 20, 20})), 2).places.empty());
  EXPECT_TRUE(WallsOf(MakeObject(MakeSphere(10, 64, 32)), 2).places.empty());
  const MeshPtr cylinder = MakePrimitive(DefaultPrimitive(PrimitiveShape::kCylinder));
  EXPECT_TRUE(WallsOf(MakeObject(cylinder), 2).places.empty());
  EXPECT_TRUE(WallsOf(Object(), 2).places.empty());
}

TEST(ThinWallsTest, CanBeCanceled) {
  SolidProgress progress;
  progress.Cancel();
  EXPECT_FALSE(FindThinWalls(MakeObject(MakeBox({20, 30, 0.5})), {}, 1, progress).has_value());
}

}  // namespace
}  // namespace mulciber
