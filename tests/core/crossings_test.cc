#include "core/geometry/crossings.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <numbers>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

struct Placed {
  MeshPtr mesh;
  Vec3d offset;
};

// One mesh from several, turned around a slanted axis so that nothing lines up with the axes.
MeshPtr Together(const std::vector<Placed>& solids, bool is_turned = false,
                 bool is_inside_out = false) {
  Matrix4 turn;
  if (is_turned) {
    const double angle = 0.7;
    Matrix4 around_z;
    around_z.at(0, 0) = around_z.at(1, 1) = std::cos(angle);
    around_z.at(1, 0) = std::sin(angle);
    around_z.at(0, 1) = -std::sin(angle);
    Matrix4 around_x;
    around_x.at(1, 1) = around_x.at(2, 2) = std::cos(angle);
    around_x.at(2, 1) = std::sin(angle);
    around_x.at(1, 2) = -std::sin(angle);
    turn = around_x * around_z;
  }
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  for (const Placed& solid : solids) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (const Vec3f& vertex : solid.mesh->vertices()) {
      vertices.push_back(ToFloat(turn.TransformPoint(ToDouble(vertex) + solid.offset)));
    }
    for (const Triangle& t : solid.mesh->triangles()) {
      triangles.push_back(
          {first + t[0], first + t[is_inside_out ? 2 : 1], first + t[is_inside_out ? 1 : 2]});
    }
  }
  auto mesh = Mesh::Create(std::move(vertices), std::move(triangles));
  return std::holds_alternative<MeshPtr>(mesh) ? std::get<MeshPtr>(mesh) : nullptr;
}

Crossings Find(const MeshPtr& mesh, const CrossingOptions& options = {}) {
  const auto result = FindCrossings(*mesh, options);
  EXPECT_TRUE(result.has_value());
  return result.value_or(Crossings{});
}

CrossingOptions InsideOut(bool is_inside_out) {
  CrossingOptions options;
  options.is_inside_out = is_inside_out;
  return options;
}

double TotalLength(const Crossings& crossings) {
  double length = 0;
  for (const auto& [a, b] : crossings.lines) {
    length += Length(ToDouble(b) - ToDouble(a));
  }
  return length;
}

TEST(CrossingsTest, FindsNothingInSolids) {
  for (const MeshPtr& mesh : {MakeBox({1, 2, 3}), MakeSphere(5, 64, 32)}) {
    for (const bool is_turned : {false, true}) {
      EXPECT_TRUE(Find(Together({{mesh, {}}}, is_turned)).lines.empty());
    }
  }
}

TEST(CrossingsTest, FollowsTheWholeLineWhereBoxesCross) {
  // Everything meets the middles of faces and their diagonals. A 1 x 1 x 1 corner sticks into the
  // other box, and its outline has 6 sides.
  const MeshPtr box = MakeBox({2, 2, 2});
  for (const bool is_turned : {false, true}) {
    const Crossings found = Find(Together({{box, {}}, {box, {1, 1, 1}}}, is_turned));
    EXPECT_NEAR(TotalLength(found), 6, 1e-3);
    EXPECT_FALSE(found.has_more);
  }
  EXPECT_NEAR(TotalLength(Find(Together({{box, {}}, {box, {0.7, 0.9, 1.2}}}))),
              2 * (1.3 + 1.1 + 0.8), 1e-3);
}

TEST(CrossingsTest, FindsCirclesWhereSpheresCross) {
  const MeshPtr sphere = MakeSphere(10, 128, 64);
  const Crossings found = Find(Together({{sphere, {}}, {sphere, {10, 0, 0}}}));
  EXPECT_NEAR(TotalLength(found), 2 * std::numbers::pi * std::sqrt(75), 0.2);
}

TEST(CrossingsTest, TouchingIsNotCrossing) {
  const MeshPtr large = MakeBox({4, 4, 4});
  const MeshPtr small = MakeBox({2, 2, 2});
  const std::initializer_list<Vec3d> places = {
      {0, 0, 4},   // Stands on it.
      {3, 0, 1},   // Beside it.
      {0, 0, -2},  // Below it.
      {3, 3, 1},   // Along an edge.
      {3, 3, 4},   // At a corner.
      {2, 2, 4},   // Stands on it and sticks out.
      {3, 1, 0},   // Beside it, with flush sides.
      {0, 0, 1},   // Inside, without touching.
  };
  for (const Vec3d& place : places) {
    for (const bool is_turned : {false, true}) {
      for (const bool is_inside_out : {false, true}) {
        const MeshPtr mesh = Together({{large, {}}, {small, place}}, is_turned, is_inside_out);
        EXPECT_TRUE(Find(mesh, InsideOut(is_inside_out)).lines.empty())
            << place.x << ' ' << place.y << ' ' << place.z << (is_turned ? " turned" : "")
            << (is_inside_out ? " inside out" : "");
      }
    }
  }
}

// Their faces lie in the same planes, so none goes through another.
TEST(CrossingsTest, FindsOverlappingSolidsWithFlushSides) {
  const MeshPtr box = MakeBox({2, 2, 2});
  for (const bool is_turned : {false, true}) {
    for (const bool is_inside_out : {false, true}) {
      const MeshPtr mesh = Together({{box, {}}, {box, {0.7, 0, 0}}}, is_turned, is_inside_out);
      const Crossings found = Find(mesh, InsideOut(is_inside_out));
      EXPECT_NEAR(TotalLength(found), 16, 1e-2);
    }
  }
}

TEST(CrossingsTest, FindsASolidThatTouchesAnotherFromInside) {
  const MeshPtr mesh = Together({{MakeBox({4, 4, 4}), {}}, {MakeBox({2, 2, 2}), {0, 0, 2}}});
  EXPECT_NEAR(TotalLength(Find(mesh)), 8, 1e-3);
}

TEST(CrossingsTest, FindsFacesThatCrossAtASharedCorner) {
  // Both start at the origin. The second passes through the first.
  auto mesh = Mesh::Create({{0, 0, 0}, {4, -2, 0}, {4, 2, 0}, {2, 0, -1}, {2, 0, 1}},
                           {{0, 1, 2}, {0, 3, 4}});
  ASSERT_TRUE(std::holds_alternative<MeshPtr>(mesh));
  EXPECT_NEAR(TotalLength(Find(std::get<MeshPtr>(mesh))), 2, 1e-5);
  // Here it goes the other way.
  mesh = Mesh::Create({{0, 0, 0}, {4, -2, 0}, {4, 2, 0}, {-2, 0, -1}, {-2, 0, 1}},
                      {{0, 1, 2}, {0, 3, 4}});
  ASSERT_TRUE(std::holds_alternative<MeshPtr>(mesh));
  EXPECT_TRUE(Find(std::get<MeshPtr>(mesh)).lines.empty());
}

// So many that the tree has several levels, and with the pairs far apart in the list of faces.
std::vector<Placed> ManyPairs(int count) {
  const MeshPtr box = MakeBox({2, 2, 2});
  std::vector<Placed> solids;
  for (const Vec3d& shift : {Vec3d{}, Vec3d{1, 1, 1}}) {
    for (int i = 0; i < count; ++i) {
      const int row = i / 20;
      solids.push_back({box, Vec3d{(i % 20) * 5.0, row * 5.0, 0} + shift});
    }
  }
  return solids;
}

TEST(CrossingsTest, FindsEachPairOnceAmongMany) {
  const std::size_t in_one = Find(Together(ManyPairs(1))).lines.size();
  const Crossings found = Find(Together(ManyPairs(400)));
  EXPECT_EQ(found.lines.size(), 400 * in_one);
  EXPECT_NEAR(TotalLength(found), 400 * 6, 0.1);
}

TEST(CrossingsTest, EndsWhenThereAreTooMany) {
  CrossingOptions options;
  options.max_lines = 100;
  const Crossings found = Find(Together(ManyPairs(400)), options);
  EXPECT_EQ(found.lines.size(), 100U);
  EXPECT_TRUE(found.has_more);
}

TEST(CrossingsTest, CanBeStopped) {
  CrossingOptions options;
  options.should_stop = [] { return true; };
  EXPECT_FALSE(FindCrossings(*MakeSphere(5, 64, 32), options).has_value());
}

// Comparing each face with every other would ask thousands of times more often.
TEST(CrossingsTest, LooksOnlyAtFacesNearEachOther) {
  std::size_t questions = 0;
  CrossingOptions options;
  options.should_stop = [&questions] {
    ++questions;
    return false;
  };
  const MeshPtr sphere = MakeSphere(5, 256, 128);
  EXPECT_TRUE(Find(sphere, options).lines.empty());
  // It asks after every 4096 steps.
  EXPECT_LT(questions * 4096, sphere->triangles().size() * 10);
}

}  // namespace
}  // namespace mulciber
