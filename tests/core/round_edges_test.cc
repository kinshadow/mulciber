#include "core/geometry/round_edges.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <numeric>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/geometry/sharp_edges.h"

namespace mulciber {
namespace {

constexpr double kPi = std::numbers::pi;

SharpEdges EdgesOf(const MeshPtr& mesh, const Matrix4& world = {}) {
  MemoryBudget memory;
  return SharpEdges::Find(mesh, world, memory).value();
}

using Outcome = std::variant<RoundedEdges, RoundEdgesError>;

Outcome Round(const SharpEdges& edges, const std::vector<std::uint32_t>& chosen, double size,
              bool is_bevel = false) {
  MemoryBudget memory;
  SolidProgress progress;
  return RoundEdges(edges, chosen, {.is_bevel = is_bevel, .size_mm = size}, memory, progress);
}

RoundedEdges Made(const SharpEdges& edges, const std::vector<std::uint32_t>& chosen, double size,
                  bool is_bevel = false) {
  Outcome outcome = Round(edges, chosen, size, is_bevel);
  if (const auto* error = std::get_if<RoundEdgesError>(&outcome)) {
    ADD_FAILURE() << "error " << static_cast<int>(error->kind) << " at " << error->edges.size();
    return {};
  }
  auto& result = std::get<RoundedEdges>(outcome);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  EXPECT_EQ(result.sources.size(), result.mesh->triangles().size());
  return std::move(result);
}

double VolumeOf(const RoundedEdges& rounded) {
  return rounded.mesh ? SolidVolume(*rounded.mesh).value_or(0) : 0;
}

std::vector<std::uint32_t> All(const SharpEdges& edges) {
  std::vector<std::uint32_t> result(edges.edges().size());
  std::iota(result.begin(), result.end(), 0U);
  return result;
}

// Those for which `is_wanted` is true at both ends.
template <typename IsWanted>
std::vector<std::uint32_t> Where(const SharpEdges& edges, IsWanted is_wanted) {
  std::vector<std::uint32_t> result;
  for (std::uint32_t i = 0; i < edges.edges().size(); ++i) {
    const SharpEdge& edge = edges.edges()[i];
    if (is_wanted(edges.places()[edge.ends[0]]) && is_wanted(edges.places()[edge.ends[1]])) {
      result.push_back(i);
    }
  }
  return result;
}

MeshPtr Moved(const MeshPtr& mesh, const Vec3d& by) {
  std::vector<Vec3f> vertices(mesh->vertices().begin(), mesh->vertices().end());
  for (Vec3f& vertex : vertices) {
    vertex = ToFloat(ToDouble(vertex) + by);
  }
  return std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {mesh->triangles().begin(), mesh->triangles().end()}));
}

MeshPtr Joined(const MeshPtr& a, const MeshPtr& b, BooleanOperation operation) {
  return std::get<BooleanResult>(Combine(*a, *b, operation)).mesh;
}

// What a quarter of a circle leaves of its square.
double Rest(double radius) { return radius * radius * (1 - kPi / 4); }

MeshPtr MakeRod(double radius, double height, int sides) {
  return MakePrimitive({.shape = PrimitiveShape::kCylinder,
                        .size = {2 * radius, 2 * radius, height},
                        .sides = sides});
}

TEST(RoundEdgesTest, FindsTheEdgesOfABox) {
  const SharpEdges edges = EdgesOf(MakeBox({10, 20, 30}));
  ASSERT_EQ(edges.edges().size(), 12);
  for (const SharpEdge& edge : edges.edges()) {
    EXPECT_NEAR(edge.bend_degrees, 90, 1e-6);
    EXPECT_FALSE(edge.is_inner);
  }
  EXPECT_EQ(edges.LineOf(3), std::vector<std::uint32_t>{3});
  EXPECT_EQ(edges.AroundSurfaceOf(0).size(), 4);
  const auto nearest = edges.NearestTo(2, {4.9, 0, 30}, 0.2);
  ASSERT_TRUE(nearest);
  EXPECT_DOUBLE_EQ(edges.places()[edges.edges()[*nearest].ends[0]].x, 5);
  EXPECT_FALSE(edges.NearestTo(2, {4, 0, 30}, 0.2));
}

TEST(RoundEdgesTest, OneEdgeOfABox) {
  const SharpEdges edges = EdgesOf(MakeBox({10, 20, 30}));
  const auto one = Where(edges, [](const Vec3d& p) { return p.x > 0 && p.z > 1; });
  ASSERT_EQ(one.size(), 1);
  EXPECT_NEAR(VolumeOf(Made(edges, one, 3)), 6000 - 20 * Rest(3), 0.3);
  EXPECT_NEAR(VolumeOf(Made(edges, one, 3, true)), 6000 - 20 * 4.5, 0.01);
}

TEST(RoundEdgesTest, AllEdgesOfABoxMakeBallsAtTheCorners) {
  const SharpEdges edges = EdgesOf(MakeBox({10, 20, 30}));
  const double r = 2;
  // A smaller box, grown by a ball.
  const double exact = 6 * 16 * 26 + 2 * r * (6 * 16 + 16 * 26 + 6 * 26) +
                       kPi * r * r * (6 + 16 + 26) + 4 * kPi / 3 * r * r * r;
  const RoundedEdges result = Made(edges, All(edges), r);
  EXPECT_NEAR(VolumeOf(result), exact, 0.005 * kPi / 2 * r * 192);
  for (const Vec3f& vertex : result.mesh->vertices()) {
    const Vec3d p = ToDouble(vertex) - Vec3d{0, 0, 15};
    const Vec3d out = {std::max(std::abs(p.x) - 3, 0.0), std::max(std::abs(p.y) - 8, 0.0),
                       std::max(std::abs(p.z) - 13, 0.0)};
    EXPECT_NEAR(Length(out), r, 1e-4);
  }
  EXPECT_LT(VolumeOf(Made(edges, All(edges), r, true)), exact);
}

TEST(RoundEdgesTest, EdgesAroundAFaceMeetInItsCorners) {
  const SharpEdges edges = EdgesOf(MakeBox({10, 20, 30}));
  const auto top = Where(edges, [](const Vec3d& p) { return p.z > 1; });
  ASSERT_EQ(top.size(), 4);
  // At each height, a smaller rectangle.
  double exact = 200 * 28;
  constexpr int kSteps = 10000;
  for (int i = 0; i < kSteps; ++i) {
    const double z = (i + 0.5) * 2 / kSteps;
    const double in = 2 - std::sqrt(4 - z * z);
    exact += (10 - 2 * in) * (20 - 2 * in) * 2 / kSteps;
  }
  const RoundedEdges result = Made(edges, top, 2);
  EXPECT_NEAR(VolumeOf(result), exact, 0.005 * kPi * 60);
  // Nothing is sharp beside the top now, but at the bottom and where the roundings meet.
  const SharpEdges after = EdgesOf(result.mesh);
  EXPECT_GT(after.edges().size(), 4 + 4);
  for (std::size_t i = 0; i < result.mesh->triangles().size(); ++i) {
    if (std::ranges::all_of(after.triangles()[i], [&](std::uint32_t corner) {
          return after.places()[corner].z > 29.999;
        })) {
      EXPECT_TRUE(after.AroundSurfaceOf(i).empty());
    }
  }
}

TEST(RoundEdgesTest, TheRimOfARodAndOfAHole) {
  const MeshPtr rod = MakeRod(10, 20, 128);
  const SharpEdges edges = EdgesOf(rod);
  const auto top = Where(edges, [](const Vec3d& p) { return p.z > 1; });
  ASSERT_EQ(top.size(), 128);
  EXPECT_EQ(edges.LineOf(top[0]), top);
  // By Pappus: the corner that goes, times the way of its middle around the axis.
  const double r = 3;
  // From the corner of the square to the middle of what goes.
  const double in = r * (5.0 / 6 - kPi / 4) / (1 - kPi / 4);
  const double gone = Rest(r) * 2 * kPi * (10 - in);
  const double before = SolidVolume(*rod).value();
  EXPECT_NEAR(before - VolumeOf(Made(edges, top, r)), gone, 0.01 * gone);
  // A hole gets wider at its rim.
  const MeshPtr plate = Joined(MakeBox({40, 40, 10}), Moved(MakeRod(10, 30, 128), {0, 0, -10}),
                               BooleanOperation::kSubtract);
  const SharpEdges around = EdgesOf(plate);
  const auto rim =
      Where(around, [](const Vec3d& p) { return p.z > 1 && std::hypot(p.x, p.y) < 11; });
  ASSERT_GE(rim.size(), 128);
  const double wider = Rest(r) * 2 * kPi * (10 + in);
  EXPECT_NEAR(SolidVolume(*plate).value() - VolumeOf(Made(around, rim, r)), wider, 0.01 * wider);
}

TEST(RoundEdgesTest, InnerEdgesAreFilled) {
  // A block on a plate.
  const MeshPtr both = Joined(MakeBox({40, 40, 5}), Moved(MakeBox({10, 10, 20}), {0, 0, 4}),
                              BooleanOperation::kMerge);
  const SharpEdges edges = EdgesOf(both);
  const auto base =
      Where(edges, [](const Vec3d& p) { return std::abs(p.z - 5) < 0.01 && std::abs(p.x) < 6; });
  ASSERT_GE(base.size(), 4);
  EXPECT_TRUE(
      std::ranges::all_of(base, [&](std::uint32_t i) { return edges.edges()[i].is_inner; }));
  const double before = SolidVolume(*both).value();
  double more = 0;
  constexpr int kSteps = 10000;
  for (int i = 0; i < kSteps; ++i) {
    const double z = (i + 0.5) * 3 / kSteps;
    const double out = 3 - std::sqrt(9 - (3 - z) * (3 - z));
    more += ((10 + 2 * out) * (10 + 2 * out) - 100) * 3 / kSteps;
  }
  EXPECT_NEAR(VolumeOf(Made(edges, base, 3)) - before, more, 0.005 * kPi / 2 * 3 * 60);
  // An upright edge of the block ends at the plate.
  const auto upright =
      Where(edges, [](const Vec3d& p) { return p.x > 4.9 && p.x < 6 && p.y > 4.9 && p.y < 6; });
  ASSERT_EQ(upright.size(), 1);
  EXPECT_NEAR(before - VolumeOf(Made(edges, upright, 3)), 19 * Rest(3), 0.005 * kPi / 2 * 3 * 19);
}

// The edges that are still sharp.
std::size_t SharpIn(const RoundedEdges& rounded) { return EdgesOf(rounded.mesh).edges().size(); }

TEST(RoundEdgesTest, OuterAndInnerEdgesMeet) {
  // An angle: all around its front and back, and inside of it.
  const MeshPtr angle = Joined(MakeBox({30, 20, 30}), Moved(MakeBox({30, 30, 30}), {10, 0, 10}),
                               BooleanOperation::kSubtract);
  const SharpEdges edges = EdgesOf(angle);
  const RoundedEdges all = Made(edges, All(edges), 3);
  EXPECT_EQ(SharpIn(all), 0);
  EXPECT_LT(VolumeOf(all), SolidVolume(*angle).value());
  // A block on a plate, rounded where it stands, and at its upright edges.
  const MeshPtr both = Joined(MakeBox({40, 40, 5}), Moved(MakeBox({10, 10, 20}), {0, 0, 4}),
                              BooleanOperation::kMerge);
  const SharpEdges block = EdgesOf(both);
  EXPECT_EQ(SharpIn(Made(block, All(block), 2)), 0);
  const auto most = Where(block, [](const Vec3d& p) { return p.z > 4 && std::abs(p.x) < 6; });
  const SharpEdges rest = EdgesOf(Made(block, most, 2).mesh);
  for (const SharpEdge& edge : rest.edges()) {
    EXPECT_FALSE(edge.is_inner);
  }
}

TEST(RoundEdgesTest, TwoRoundingsThatTouchBothFitAndThoseThatOverlapDoNot) {
  const SharpEdges edges = EdgesOf(MakeBox({10, 20, 30}));
  const auto sides = Where(edges, [](const Vec3d& p) { return p.y > 0 && p.z > 1; });
  const auto across = Where(edges, [](const Vec3d& p) { return p.z > 1; });
  std::vector<std::uint32_t> two;
  for (const std::uint32_t i : across) {
    if (std::ranges::find(sides, i) == sides.end() &&
        edges.places()[edges.edges()[i].ends[0]].x == edges.places()[edges.edges()[i].ends[1]].x) {
      two.push_back(i);
    }
  }
  ASSERT_EQ(two.size(), 2);
  EXPECT_NEAR(VolumeOf(Made(edges, two, 5)), 6000 - 40 * Rest(5), 0.005 * kPi * 5 * 20);
  const Outcome outcome = Round(edges, two, 6);
  ASSERT_TRUE(std::holds_alternative<RoundEdgesError>(outcome));
  EXPECT_EQ(std::get<RoundEdgesError>(outcome).edges, two);
}

TEST(RoundEdgesTest, FollowsACurvedSurfaceBesideAnEdge) {
  // Half a rod, lying on its flat side. The ball touches the flat side and the round one.
  const MeshPtr half = Joined(MakeRod(10, 20, 256), Moved(MakeBox({40, 20, 40}), {0, -10, -10}),
                              BooleanOperation::kSubtract);
  const SharpEdges edges = EdgesOf(half);
  const auto along = Where(edges, [](const Vec3d& p) { return p.x > 9 && p.y < 0.01; });
  ASSERT_EQ(along.size(), 1);
  const double r = 2;
  // The middle is r above the flat side and 10 - r from the axis.
  const Vec3d middle = {std::sqrt(64.0 - 4), r, 0};
  const double angle = std::atan2(middle.y, middle.x);
  // Sector of the rod, without a triangle, and without a sector of the ball.
  const double gone =
      (angle * 100 / 2 - middle.x * middle.y / 2 - (angle + kPi / 2) * r * r / 2) * 20;
  const double before = SolidVolume(*half).value();
  EXPECT_NEAR(before - VolumeOf(Made(edges, along, r)), gone, 0.03 * gone);
}

TEST(RoundEdgesTest, CornersMayBeALittleOff) {
  // Two holes that cross, as in a file with few digits.
  const MeshPtr holed = Joined(MakeBox({30, 30, 30}), Moved(MakeRod(5, 50, 64), {3, 0, -10}),
                               BooleanOperation::kSubtract);
  const MeshPtr rod = MakeRod(4, 60, 48);
  std::vector<Vec3f> lying(rod->vertices().begin(), rod->vertices().end());
  for (Vec3f& p : lying) {
    p = {p.x, p.z - 30, 15 - p.y};
  }
  const MeshPtr across = std::get<MeshPtr>(
      Mesh::Create(std::move(lying), {rod->triangles().begin(), rod->triangles().end()}));
  const MeshPtr both = Joined(holed, across, BooleanOperation::kSubtract);
  std::vector<Vec3f> vertices(both->vertices().begin(), both->vertices().end());
  const double cosine = std::cos(0.3);
  const double sine = std::sin(0.3);
  for (Vec3f& p : vertices) {
    const Vec3d turned = {p.x * cosine - p.y * sine, p.x * sine + p.y * cosine, p.z};
    const auto rounded = [](double value) { return std::round(value * 5000) / 5000; };
    p = ToFloat({rounded(turned.x), rounded(turned.y), rounded(turned.z)});
  }
  const MeshPtr rough = std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {both->triangles().begin(), both->triangles().end()}));
  const SharpEdges edges = EdgesOf(rough);
  const double before = SolidVolume(*rough).value();
  const double less = before - VolumeOf(Made(edges, All(edges), 1));
  EXPECT_GT(less, 80);
  EXPECT_LT(less, 200);
}

TEST(RoundEdgesTest, SaysWhereThereIsTooLittleRoom) {
  const SharpEdges edges = EdgesOf(MakeBox({10, 20, 30}));
  const auto one = Where(edges, [](const Vec3d& p) { return p.x > 0 && p.z > 1; });
  for (const bool is_bevel : {false, true}) {
    const Outcome outcome = Round(edges, one, 12, is_bevel);
    ASSERT_TRUE(std::holds_alternative<RoundEdgesError>(outcome));
    const auto& error = std::get<RoundEdgesError>(outcome);
    EXPECT_EQ(error.kind, RoundEdgesError::Kind::kTooLarge);
    EXPECT_EQ(error.edges, one);
  }
  const SharpEdges rod = EdgesOf(MakeRod(5, 20, 64));
  const auto top = Where(rod, [](const Vec3d& p) { return p.z > 1; });
  EXPECT_GT(VolumeOf(Made(rod, top, 4.9)), 0);
  EXPECT_TRUE(std::holds_alternative<RoundEdgesError>(Round(rod, top, 5.5)));
}

TEST(RoundEdgesTest, SizesAreThoseInTheWorld) {
  Matrix4 wide;
  wide.at(0, 0) = -4;  // Mirrored too.
  const SharpEdges edges = EdgesOf(MakeBox({10, 20, 30}), wide);
  const auto one = Where(edges, [](const Vec3d& p) { return p.x > 0 && p.z > 1; });
  ASSERT_EQ(one.size(), 1);
  EXPECT_NEAR(4 * VolumeOf(Made(edges, one, 3)), 24000 - 20 * Rest(3), 0.5);
}

TEST(RoundEdgesTest, RefusesAnOpenMesh) {
  const MeshPtr box = MakeBox({10, 10, 10});
  std::vector<Triangle> triangles(box->triangles().begin(), box->triangles().end());
  triangles.pop_back();
  const auto open = std::get<MeshPtr>(
      Mesh::Create({box->vertices().begin(), box->vertices().end()}, std::move(triangles)));
  MemoryBudget memory;
  EXPECT_FALSE(SharpEdges::Find(open, {}, memory));
}

}  // namespace
}  // namespace mulciber
