#include "core/geometry/offset_surface.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/mesh_check.h"
#include "core/geometry/primitives.h"
#include "core/geometry/surface_finder.h"

namespace mulciber {
namespace {

using Outcome = std::variant<OffsetSurface, OffsetError>;

Outcome Offset(const MeshPtr& mesh, double distance, const Matrix4& world = {}) {
  SolidProgress progress;
  MemoryBudget memory;
  return MakeOffsetSurface(*mesh, world, distance, memory, progress);
}

OffsetSurface Made(const MeshPtr& mesh, double distance, const Matrix4& world = {}) {
  Outcome outcome = Offset(mesh, distance, world);
  if (const auto* error = std::get_if<OffsetError>(&outcome)) {
    ADD_FAILURE() << "error " << static_cast<int>(*error);
    return {};
  }
  auto& result = std::get<OffsetSurface>(outcome);
  EXPECT_TRUE(CheckMesh(*result.mesh).is_solid());
  return std::move(result);
}

double VolumeOf(const MeshPtr& mesh) { return SolidVolume(*mesh).value_or(0); }

// Stands on z = 0.
MeshPtr MakeRod(double radius, double height, std::size_t sides) {
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  const auto count = static_cast<std::uint32_t>(sides);
  for (std::uint32_t i = 0; i < count; ++i) {
    const double angle = 2 * std::numbers::pi * i / count;
    for (const double z : {0.0, height}) {
      vertices.push_back(ToFloat({radius * std::cos(angle), radius * std::sin(angle), z}));
    }
    const std::uint32_t here = i * 2;
    const std::uint32_t next = (i + 1) % count * 2;
    triangles.push_back({here, next, next + 1});
    triangles.push_back({here, next + 1, here + 1});
    triangles.push_back({count * 2, next, here});
    triangles.push_back({count * 2 + 1, here + 1, next + 1});
  }
  vertices.push_back({});
  vertices.push_back(ToFloat({0, 0, height}));
  return std::get<MeshPtr>(Mesh::Create(std::move(vertices), std::move(triangles)));
}

MeshPtr With(const MeshPtr& a, const MeshPtr& b, const Vec3d& move,
             BooleanOperation operation = BooleanOperation::kMerge) {
  std::vector<Vec3f> vertices(b->vertices().begin(), b->vertices().end());
  for (Vec3f& vertex : vertices) {
    vertex = ToFloat(ToDouble(vertex) + move);
  }
  const auto moved = std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {b->triangles().begin(), b->triangles().end()}));
  return std::get<BooleanResult>(Combine(*a, *moved, operation)).mesh;
}

// The same surfaces in one mesh, whether or not they touch.
MeshPtr Together(const MeshPtr& a, const MeshPtr& b, const Vec3d& move, bool turns = false) {
  std::vector<Vec3f> vertices(a->vertices().begin(), a->vertices().end());
  std::vector<Triangle> triangles(a->triangles().begin(), a->triangles().end());
  const auto first = static_cast<std::uint32_t>(vertices.size());
  for (const Vec3f& vertex : b->vertices()) {
    vertices.push_back(ToFloat(ToDouble(vertex) + move));
  }
  for (Triangle t : b->triangles()) {
    if (turns) {
      std::swap(t[1], t[2]);
    }
    triangles.push_back({t[0] + first, t[1] + first, t[2] + first});
  }
  return std::get<MeshPtr>(Mesh::Create(std::move(vertices), std::move(triangles)));
}

TEST(OffsetSurfaceTest, ABoxGrowsAndShrinksExactly) {
  const MeshPtr box = MakeBox({10, 20, 30});
  const OffsetSurface larger = Made(box, 0.2);
  EXPECT_NEAR(VolumeOf(larger.mesh), 10.4 * 20.4 * 30.4, 0.01);
  EXPECT_LT(larger.most_off_mm, 1e-6);
  EXPECT_TRUE(larger.sources.empty());
  EXPECT_TRUE(std::ranges::equal(larger.mesh->triangles(), box->triangles()));
  EXPECT_NEAR(VolumeOf(Made(box, -0.2).mesh), 9.6 * 19.6 * 29.6, 0.01);
  EXPECT_NEAR(VolumeOf(Made(box, -4.9).mesh), 0.2 * 10.2 * 20.2, 0.01);
}

TEST(OffsetSurfaceTest, WhatIsTooThinGoes) {
  const MeshPtr box = MakeBox({10, 20, 30});
  for (const double distance : {-5.1, -10.1, -14.0, -15.1, -40.0}) {
    const Outcome outcome = Offset(box, distance);
    ASSERT_TRUE(std::holds_alternative<OffsetError>(outcome)) << distance;
    EXPECT_EQ(std::get<OffsetError>(outcome), OffsetError::kNothingLeft) << distance;
  }
  // A plate beside a block goes, and the block stays.
  const MeshPtr both = With(MakeBox({10, 10, 10}), MakeBox({20, 10, 1}), {14, 0, 0});
  const OffsetSurface smaller = Made(both, -0.6);
  EXPECT_NEAR(VolumeOf(smaller.mesh), 8.8 * 8.8 * 8.8, 0.05);
  EXPECT_LT(smaller.short_area_mm2, 0.01);
}

TEST(OffsetSurfaceTest, ARodThatIsThinInTwoDirectionsIsNotTakenForASolid) {
  const MeshPtr rod = MakeBox({1, 1, 20});
  EXPECT_TRUE(std::holds_alternative<OffsetError>(Offset(rod, -0.6)));
  const MeshPtr both = Together(MakeBox({10, 10, 10}), rod, {20, 0, 0});
  EXPECT_NEAR(VolumeOf(Made(both, -0.6).mesh), 8.8 * 8.8 * 8.8, 0.05);
  // The same if it is joined to a block.
  const MeshPtr joined = With(MakeBox({10, 10, 10}), rod, {0, 0, 5});
  EXPECT_NEAR(VolumeOf(Made(joined, -0.6).mesh), 8.8 * 8.8 * 8.8, 0.05);
  EXPECT_EQ(Made(joined, -0.4).short_area_mm2, 0);
}

TEST(OffsetSurfaceTest, AHoleGetsSmallerWhenTheSolidGrows) {
  const MeshPtr frame =
      With(MakeBox({20, 20, 10}), MakeBox({6, 6, 30}), {0, 0, -10}, BooleanOperation::kSubtract);
  EXPECT_NEAR(VolumeOf(Made(frame, 0.5).mesh), (21.0 * 21 - 5.0 * 5) * 11, 0.05);
  EXPECT_NEAR(VolumeOf(Made(frame, -0.5).mesh), (19.0 * 19 - 7.0 * 7) * 9, 0.05);
  // It closes.
  EXPECT_NEAR(VolumeOf(Made(frame, 3.5).mesh), 27.0 * 27 * 17, 0.5);
}

TEST(OffsetSurfaceTest, ASpaceInsideHasWallsToo) {
  const MeshPtr hollow = Together(MakeBox({20, 20, 20}), MakeBox({16, 16, 16}), {0, 0, 2}, true);
  const auto cube = [](double size) { return size * size * size; };
  EXPECT_NEAR(VolumeOf(Made(hollow, -0.5).mesh), cube(19) - cube(17), 0.1);
  EXPECT_NEAR(VolumeOf(Made(hollow, 0.5).mesh), cube(21) - cube(15), 0.1);
  EXPECT_NEAR(VolumeOf(Made(hollow, 8.5).mesh), cube(37), 1);
  EXPECT_TRUE(std::holds_alternative<OffsetError>(Offset(hollow, -1.1)));
}

TEST(OffsetSurfaceTest, WhatMeetsBecomesOne) {
  const MeshPtr box = MakeBox({10, 10, 10});
  const MeshPtr pair = Together(box, box, {10.5, 0, 0});
  EXPECT_NEAR(VolumeOf(Made(pair, 0.2).mesh), 2 * 10.4 * 10.4 * 10.4, 0.05);
  EXPECT_NEAR(VolumeOf(Made(pair, 0.5).mesh), 21.5 * 11 * 11, 0.05);
  // Two that touch along an edge come apart.
  const MeshPtr touching = Together(box, box, {10, 10, 0});
  EXPECT_NEAR(VolumeOf(Made(touching, -0.5).mesh), 2 * 9.0 * 9 * 9, 0.05);
}

TEST(OffsetSurfaceTest, RoundShapesKeepTheirForm) {
  const MeshPtr ball = MakeSphere(10, 96, 48);
  for (const double distance : {-3.0, -0.2, 0.2, 5.0}) {
    const OffsetSurface result = Made(ball, distance);
    EXPECT_LT(result.most_off_mm, 0.002 * std::abs(distance)) << distance;
    const Vec3d middle = result.mesh->bounds().center();
    for (const Vec3f& vertex : result.mesh->vertices()) {
      EXPECT_NEAR(Length(ToDouble(vertex) - middle), 10 + distance, 0.003 * std::abs(distance));
    }
  }
}

TEST(OffsetSurfaceTest, TheDistanceIsMeasuredInTheWorld) {
  const MeshPtr box = MakeBox({10, 10, 10});
  Matrix4 wide;
  wide.at(0, 0) = 4;
  const auto volume_in_world = [&](const OffsetSurface& result, double scale) {
    return VolumeOf(result.mesh) * scale;
  };
  EXPECT_NEAR(volume_in_world(Made(box, 0.5, wide), 4), 41.0 * 11 * 11, 0.1);
  wide.at(0, 0) = -4;  // Mirrored.
  EXPECT_NEAR(volume_in_world(Made(box, -0.5, wide), 4), 39.0 * 9 * 9, 0.1);
  Matrix4 turned = Matrix4::Translation({100, 50, 3});
  turned.at(0, 0) = 0;
  turned.at(0, 1) = -1;
  turned.at(1, 0) = 1;
  turned.at(1, 1) = 0;
  EXPECT_NEAR(volume_in_world(Made(box, 0.5, turned), 1), 11.0 * 11 * 11, 0.1);
}

TEST(OffsetSurfaceTest, ASolidThatIsInsideOutStaysSo) {
  const MeshPtr box = MakeBox({10, 10, 10});
  std::vector<Triangle> triangles(box->triangles().begin(), box->triangles().end());
  for (Triangle& t : triangles) {
    std::swap(t[1], t[2]);
  }
  const auto turned = std::get<MeshPtr>(
      Mesh::Create({box->vertices().begin(), box->vertices().end()}, std::move(triangles)));
  Outcome outcome = Offset(turned, 0.5);
  ASSERT_TRUE(std::holds_alternative<OffsetSurface>(outcome));
  EXPECT_NEAR(VolumeOf(std::get<OffsetSurface>(outcome).mesh), -11.0 * 11 * 11, 0.05);
}

TEST(OffsetSurfaceTest, AWavySurfaceIsAtTheDistanceAlmostEverywhere) {
  const MeshPtr ball = MakeSphere(20, 160, 80);
  std::vector<Vec3f> vertices(ball->vertices().begin(), ball->vertices().end());
  const Vec3d middle = ball->bounds().center();
  for (Vec3f& vertex : vertices) {
    const Vec3d v = ToDouble(vertex) - middle;
    const double wave = std::sin(v.x * 0.7) * std::cos(v.y * 0.9) * std::sin(v.z * 0.6 + 1);
    vertex = ToFloat(middle + v * (1 + wave * 0.06));
  }
  const auto wavy = std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {ball->triangles().begin(), ball->triangles().end()}));
  const SurfaceFinder old(*wavy);
  for (const double distance : {-1.0, -0.2, 0.2, 1.0}) {
    const OffsetSurface result = Made(wavy, distance);
    std::size_t wrong = 0;
    for (const Triangle& t : result.mesh->triangles()) {
      const Vec3d place =
          (ToDouble(result.mesh->vertices()[t[0]]) + ToDouble(result.mesh->vertices()[t[1]]) +
           ToDouble(result.mesh->vertices()[t[2]])) *
          (1.0 / 3);
      const double is = old.NearestTo(place).distance;
      wrong += std::abs(is - std::abs(distance)) > 0.1 * std::abs(distance) ? 1U : 0U;
    }
    EXPECT_LT(static_cast<double>(wrong),
              0.03 * static_cast<double>(result.mesh->triangles().size()))
        << distance;
  }
}

TEST(OffsetSurfaceTest, AHoleCanGetVerySmall) {
  for (const std::size_t sides : {32U, 600U, 2000U}) {
    const MeshPtr plate = With(MakeBox({20, 20, 10}), MakeRod(3, 30, sides), {0, 0, -10},
                               BooleanOperation::kSubtract);
    const OffsetSurface result = Made(plate, 2.9);
    // Measured at the middle of a side, where it was a little less than 3.
    const double angle = std::numbers::pi / static_cast<double>(sides);
    const double inner = 3 * std::cos(angle) - 2.9;
    const double hole = static_cast<double>(sides) * inner * inner * std::tan(angle);
    EXPECT_NEAR(VolumeOf(result.mesh), (25.8 * 25.8 - hole) * 15.8, 0.05) << sides;
    EXPECT_EQ(result.short_area_mm2, 0) << sides;
  }
  // It closes.
  const MeshPtr plate =
      With(MakeBox({20, 20, 10}), MakeRod(3, 30, 32), {0, 0, -10}, BooleanOperation::kSubtract);
  EXPECT_NEAR(VolumeOf(Made(plate, 3.6).mesh), 27.2 * 27.2 * 17.2, 0.5);
}

TEST(OffsetSurfaceTest, SaysWhereTrianglesComeFromIfAsked) {
  const MeshPtr frame =
      With(MakeBox({20, 20, 10}), MakeBox({6, 6, 30}), {0, 0, -10}, BooleanOperation::kSubtract);
  for (const bool is_traced : {true, false}) {
    SolidProgress progress;
    MemoryBudget memory;
    Outcome outcome = MakeOffsetSurface(*frame, {}, 3.5, memory, progress, is_traced);
    ASSERT_TRUE(std::holds_alternative<OffsetSurface>(outcome));
    const auto& result = std::get<OffsetSurface>(outcome);
    ASSERT_EQ(result.sources.size(), result.mesh->triangles().size());
    for (std::size_t i = 0; is_traced && i < result.sources.size(); ++i) {
      const Triangle& now = result.mesh->triangles()[i];
      ASSERT_LT(result.sources[i].triangle, frame->triangles().size());
      const Triangle& old = frame->triangles()[result.sources[i].triangle];
      const auto normal = [](const Mesh& mesh, const Triangle& t) {
        const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
        return Normalized(
            Cross(ToDouble(mesh.vertices()[t[1]]) - a, ToDouble(mesh.vertices()[t[2]]) - a));
      };
      EXPECT_GT(Dot(normal(*result.mesh, now), normal(*frame, old)), 0.99);
    }
  }
}

TEST(OffsetSurfaceTest, RefusesWhatIsNotSolidAndCanBeCanceled) {
  const MeshPtr box = MakeBox({10, 10, 10});
  std::vector<Triangle> triangles(box->triangles().begin(), box->triangles().end());
  triangles.pop_back();
  const auto open = std::get<MeshPtr>(
      Mesh::Create({box->vertices().begin(), box->vertices().end()}, std::move(triangles)));
  EXPECT_EQ(std::get<OffsetError>(Offset(open, 0.5)), OffsetError::kNotSolid);
  SolidProgress progress;
  progress.Cancel();
  MemoryBudget memory;
  EXPECT_EQ(std::get<OffsetError>(MakeOffsetSurface(*box, {}, 0.5, memory, progress)),
            OffsetError::kCanceled);
}

}  // namespace
}  // namespace mulciber
