#include "core/document/place.h"

#include <gtest/gtest.h>

#include <cmath>

namespace mulciber {
namespace {

void ExpectNear(const Vec3d& actual, const Vec3d& expected, double tolerance = 1e-9) {
  EXPECT_NEAR(actual.x, expected.x, tolerance);
  EXPECT_NEAR(actual.y, expected.y, tolerance);
  EXPECT_NEAR(actual.z, expected.z, tolerance);
}

// A flat square with sides of 10 mm.
Feature Face(const Vec3d& middle, const Vec3d& normal, const Vec3d& clicked) {
  const Vec3d x =
      Normalized(std::abs(normal.z) > 0.9 ? Cross({0, 1, 0}, normal) : Cross({0, 0, 1}, normal)) *
      5;
  const Vec3d y = Normalized(Cross(normal, x)) * 5;
  Feature face;
  face.kind = Feature::Kind::kFace;
  face.point = clicked;
  face.direction = normal;
  face.surface = {{middle - x - y, middle + x - y, middle + x + y},
                  {middle - x - y, middle + x + y, middle - x + y}};
  return face;
}
Feature Face(const Vec3d& middle, const Vec3d& normal) { return Face(middle, normal, middle); }

Feature Hole(const Vec3d& middle, const Vec3d& axis) {
  Feature hole;
  hole.kind = Feature::Kind::kRound;
  hole.point = middle;
  hole.direction = axis;
  hole.radius = 2;
  hole.sweep_degrees = 360;
  hole.is_hole = true;
  return hole;
}

TEST(PlaceTest, FacesTouchAndLookAtEachOther) {
  const Vec3d directions[] = {{0, 0, 1},
                              {0, 0, -1},
                              {1, 0, 0},
                              {0, -1, 0},
                              Normalized({1, 2, 3}),
                              Normalized({-1, 0.1, -4})};
  for (const Vec3d& from : directions) {
    for (const Vec3d& to : directions) {
      const Feature moving = Face({10, 20, 30}, from);
      const auto change = PlacementOf(moving, Face({-5, 7, 100}, to), {.gap_mm = 0.25});
      ASSERT_TRUE(change);
      ExpectNear(change->TransformPoint({10, 20, 30}), Vec3d{-5, 7, 100} + to * 0.25);
      ExpectNear(change->TransformVector(from), to * -1);
      // It isn't mirrored or stretched.
      const Vec3d x = change->TransformVector({1, 0, 0});
      const Vec3d y = change->TransformVector({0, 1, 0});
      ExpectNear(Cross(x, y), change->TransformVector({0, 0, 1}));
      EXPECT_NEAR(Length(x), 1, 1e-12);
    }
  }
}

TEST(PlaceTest, FacesThatAlreadyFitTurnNothing) {
  const auto change = PlacementOf(Face({3, 4, 10}, {0, 0, -1}), Face({0, 0, 5}, {0, 0, 1}), {});
  ASSERT_TRUE(change);
  // Exactly, so that nothing is off by a last digit.
  EXPECT_EQ(change->TransformVector({1, 0, 0}), (Vec3d{1, 0, 0}));
  EXPECT_EQ(change->TransformVector({0, 1, 0}), (Vec3d{0, 1, 0}));
  ExpectNear(change->TransformPoint({3, 4, 10}), {0, 0, 5});
}

TEST(PlaceTest, WhatStandsGoesOnStandingWhenItTurnsAround) {
  // Both look to the right, so one turns by half a turn.
  const auto change = PlacementOf(Face({5, 0, 5}, {1, 0, 0}), Face({30, 0, 5}, {1, 0, 0}), {});
  ASSERT_TRUE(change);
  ExpectNear(change->TransformVector({0, 0, 1}), {0, 0, 1});
}

TEST(PlaceTest, FacesCanLookTheSameWay) {
  const auto change = PlacementOf(Face({0, 0, 10}, {0, 0, 1}), Face({50, 0, 25}, {0, 0, 1}),
                                  {.is_turned_over = true});
  ASSERT_TRUE(change);
  EXPECT_EQ(*change, Matrix4::Translation({50, 0, 15}));
}

TEST(PlaceTest, ChoosesWhereOnTheFace) {
  using LineUp = PlaceOptions::LineUp;
  const Feature moving = Face({0, 0, 0}, {0, 0, -1}, {4, 4, 0});
  const Feature target = Face({100, 0, 20}, {0, 0, 1}, {97, -2, 20});
  const auto moved = [&](LineUp line_up) {
    return PlacementOf(moving, target, {.line_up = line_up})->TransformPoint({0, 0, 0});
  };
  ExpectNear(moved(LineUp::kMiddles), {100, 0, 20});
  ExpectNear(moved(LineUp::kClicked), {93, -6, 20});
  ExpectNear(moved(LineUp::kNothing), {0, 0, 20});
}

TEST(PlaceTest, ShiftsAndTurnsOnTheFace) {
  const PlaceOptions options{.shift_x_mm = 2, .shift_y_mm = 3, .turn_degrees = 90};
  const auto on_top =
      PlacementOf(Face({0, 0, 0}, {0, 0, -1}), Face({0, 0, 20}, {0, 0, 1}), options);
  ASSERT_TRUE(on_top);
  ExpectNear(on_top->TransformPoint({0, 0, 0}), {2, 3, 20});
  ExpectNear(on_top->TransformVector({1, 0, 0}), {0, 1, 0});

  // On a wall, across is level and up is up.
  const auto on_wall =
      PlacementOf(Face({0, 0, 0}, {0, 0, -1}), Face({0, -10, 20}, {0, -1, 0}), options);
  ASSERT_TRUE(on_wall);
  ExpectNear(on_wall->TransformPoint({0, 0, 0}), {2, -10, 23});
}

TEST(PlaceTest, HolesGetTheSameAxis) {
  const Feature moving = Hole({10, 0, 5}, Normalized({0.1, 0, 1}));
  const Feature target = Hole({40, 30, 50}, {0, 0, -1});
  const auto change = PlacementOf(moving, target, {});
  ASSERT_TRUE(change);
  // It turns by a few degrees, not end over end, and keeps its height.
  ExpectNear(change->TransformVector(moving.direction), {0, 0, 1});
  ExpectNear(change->TransformPoint(moving.point), {40, 30, 5});

  const auto level = PlacementOf(moving, target, {.gap_mm = 1, .lines_up_heights = true});
  ASSERT_TRUE(level);
  ExpectNear(level->TransformPoint(moving.point), {40, 30, 49});

  const auto over = PlacementOf(moving, target, {.is_turned_over = true});
  ASSERT_TRUE(over);
  ExpectNear(over->TransformVector(moving.direction), {0, 0, -1});
}

TEST(PlaceTest, AFaceDoesNotGoWithAHole) {
  const Feature face = Face({0, 0, 0}, {0, 0, 1});
  const Feature hole = Hole({0, 0, 0}, {0, 0, 1});
  EXPECT_FALSE(PlacementOf(face, hole, {}));
  EXPECT_FALSE(PlacementOf(hole, face, {}));
  EXPECT_FALSE(PlacementOf(Feature{}, face, {}));
  // A rounded corner has an axis, but nobody means that.
  Feature corner = hole;
  corner.sweep_degrees = 90;
  EXPECT_FALSE(PlacementOf(corner, hole, {}));
}

TEST(PlaceTest, TheMiddleOfAFaceDependsOnItsArea) {
  Feature face = Face({5, 5, 0}, {0, 0, 1});
  // Another triangle beside it, with half its area.
  face.surface.push_back({Vec3d{10, 0, 0}, Vec3d{20, 0, 0}, Vec3d{10, 10, 0}});
  ExpectNear(MiddleOfFace(face), {(5.0 * 2 + 40.0 / 3) / 3, (5.0 * 2 + 10.0 / 3) / 3, 0});
}

}  // namespace
}  // namespace mulciber
