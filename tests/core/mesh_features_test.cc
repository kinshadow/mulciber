#include "core/geometry/mesh_features.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/primitives.h"

namespace mulciber {
namespace {

using Kind = Feature::Kind;

void ExpectNear(const Vec3d& actual, const Vec3d& expected, double tolerance = 1e-3) {
  EXPECT_NEAR(actual.x, expected.x, tolerance);
  EXPECT_NEAR(actual.y, expected.y, tolerance);
  EXPECT_NEAR(actual.z, expected.z, tolerance);
}

// The feature at the place of the surface that is nearest to `place`.
Feature FeatureNear(const MeshPtr& mesh, const Vec3d& place, const Matrix4& world = {},
                    double reach_mm = 0.3) {
  std::size_t nearest = 0;
  NearestPoints points{{}, {1e9, 0, 0}};
  for (std::size_t i = 0; i < mesh->triangles().size(); ++i) {
    const auto corner = [&](std::size_t number) {
      return world.TransformPoint(ToDouble(mesh->vertices()[mesh->triangles()[i].at(number)]));
    };
    const NearestPoints here =
        NearestOf(Facet{corner(0), corner(1), corner(2)}, Facet{place, place, place});
    if (here.Distance() < points.Distance()) {
      points = here;
      nearest = i;
    }
  }
  return MeshFeatures(mesh).At(nearest, points.on_first, world, reach_mm);
}

MeshPtr Tube(double outer, double inner, double height, int sides) {
  return MakePrimitive({.shape = PrimitiveShape::kTube,
                        .size = {outer, outer, height},
                        .wall = (outer - inner) / 2,
                        .sides = sides});
}

TEST(MeshFeaturesTest, FindsCornersEdgesAndFacesOfABox) {
  const MeshPtr box = MakeBox({20, 30, 40});
  const Feature corner = FeatureNear(box, {10.1, 15, 40});
  EXPECT_EQ(corner.kind, Kind::kCorner);
  ExpectNear(corner.point, {10, 15, 40});

  const Feature edge = FeatureNear(box, {10, 3, 39.9});
  EXPECT_EQ(edge.kind, Kind::kEdge);
  EXPECT_NEAR(edge.length, 30, 1e-6);
  EXPECT_NEAR(std::abs(edge.direction.y), 1, 1e-9);
  ExpectNear(edge.point, {10, 0, 40});

  const Feature face = FeatureNear(box, {10, 3, 20});
  EXPECT_EQ(face.kind, Kind::kFace);
  EXPECT_NEAR(face.area, 1200, 1e-3);
  ExpectNear(face.direction, {1, 0, 0});
  EXPECT_EQ(face.outline.size(), 4U);
}

TEST(MeshFeaturesTest, FacesOfMirroredObjectsStillPointOutward) {
  Matrix4 mirrored;
  mirrored.at(0, 0) = -2;
  const Feature face = FeatureNear(MakeBox({20, 30, 40}), {20, 3, 20}, mirrored);
  EXPECT_EQ(face.kind, Kind::kFace);
  ExpectNear(face.direction, {1, 0, 0});
  EXPECT_NEAR(face.area, 1200, 1e-3);
}

TEST(MeshFeaturesTest, FindsTheWallAndTheRimOfAHole) {
  for (const int sides : {16, 32, 64, 256}) {
    const Matrix4 moved = Matrix4::Translation({200, 100, 0});
    const MeshPtr tube = Tube(30, 5, 12, sides);
    const Feature hole = FeatureNear(tube, {202.4, 100.1, 6}, moved, 0.05);
    ASSERT_EQ(hole.kind, Kind::kRound) << sides;
    EXPECT_TRUE(hole.is_hole);
    EXPECT_TRUE(hole.uses_middle());
    EXPECT_NEAR(hole.radius, 2.5, 1e-3);
    EXPECT_NEAR(hole.length, 12, 1e-4);
    EXPECT_NEAR(hole.sweep_degrees, 360, 1e-6);
    ExpectNear(hole.point, {200, 100, 6});

    const Feature outside = FeatureNear(tube, {215, 100.2, 6}, moved, 0.05);
    ASSERT_EQ(outside.kind, Kind::kRound);
    EXPECT_FALSE(outside.is_hole);
    EXPECT_NEAR(outside.radius, 15, 1e-3);

    const Feature rim = FeatureNear(tube, {202.5, 100.01, 12}, moved, 0.1);
    ASSERT_EQ(rim.kind, Kind::kCircle) << sides;
    EXPECT_NEAR(rim.radius, 2.5, 1e-3);
    ExpectNear(rim.point, {200, 100, 12});
    EXPECT_EQ(rim.outline.size(), static_cast<std::size_t>(sides));
  }
}

TEST(MeshFeaturesTest, SqueezedHolesAreNotRound) {
  Matrix4 squeezed;
  squeezed.at(1, 1) = 0.8;
  const Feature wall = FeatureNear(Tube(30, 10, 12, 64), {5, 0.1, 6}, squeezed, 0.01);
  EXPECT_EQ(wall.kind, Kind::kFace);
  const Feature rim = FeatureNear(Tube(30, 10, 12, 64), {5, 0.1, 12}, squeezed, 0.1);
  EXPECT_EQ(rim.kind, Kind::kEdge);
  // Made longer along its axis, a hole stays round.
  Matrix4 longer;
  longer.at(2, 2) = 3;
  EXPECT_EQ(FeatureNear(Tube(30, 10, 12, 64), {5, 0.1, 6}, longer, 0.01).kind, Kind::kRound);
}

TEST(MeshFeaturesTest, OtherCurvedSurfacesAreNotHoles) {
  for (const PrimitiveShape shape : {PrimitiveShape::kSphere, PrimitiveShape::kCone}) {
    const Feature feature =
        FeatureNear(MakePrimitive(DefaultPrimitive(shape)), {7, 1, 9}, {}, 0.001);
    EXPECT_NE(feature.kind, Kind::kRound) << static_cast<int>(shape);
  }
}

// A plate that is 20 mm long, 10 mm deep and 4 mm high, with two of its corners rounded.
MeshPtr PlateWithRoundCorners(double radius, int steps) {
  std::vector<Vec3d> outline = {{0, 0, 0}, {20, 0, 0}};
  for (int corner = 0; corner < 2; ++corner) {
    const Vec3d middle{corner == 0 ? 20 - radius : radius, 10 - radius, 0};
    for (int i = 0; i <= steps; ++i) {
      const double angle = std::numbers::pi / 2 * (corner + static_cast<double>(i) / steps);
      outline.push_back(middle + Vec3d{std::cos(angle), std::sin(angle), 0} * radius);
    }
  }
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  const auto count = static_cast<std::uint32_t>(outline.size());
  for (const double height : {0.0, 4.0}) {
    for (const Vec3d& point : outline) {
      vertices.push_back(ToFloat(point + Vec3d{0, 0, height}));
    }
  }
  for (std::uint32_t i = 0; i < count; ++i) {
    const std::uint32_t next = (i + 1) % count;
    triangles.push_back({i, next, next + count});
    triangles.push_back({i, next + count, i + count});
    if (i > 0 && next > 0) {
      triangles.push_back({0, next, i});
      triangles.push_back({count, i + count, next + count});
    }
  }
  return std::get<MeshPtr>(Mesh::Create(std::move(vertices), std::move(triangles)));
}

TEST(MeshFeaturesTest, TellsRoundedCornersFromTheStraightSidesBesideThem) {
  const MeshPtr plate = PlateWithRoundCorners(3, 12);
  const Feature corner = FeatureNear(plate, {17 + 3 * 0.7, 7 + 3 * 0.7, 2}, {}, 0.01);
  ASSERT_EQ(corner.kind, Kind::kRound);
  EXPECT_FALSE(corner.is_hole);
  EXPECT_FALSE(corner.uses_middle());
  EXPECT_NEAR(corner.radius, 3, 2e-3);
  EXPECT_NEAR(corner.sweep_degrees, 90, 0.1);
  const Feature rim = FeatureNear(plate, {17 + 3 * 0.7, 7 + 3 * 0.7, 4}, {}, 0.1);
  ASSERT_EQ(rim.kind, Kind::kCircle);
  EXPECT_NEAR(rim.sweep_degrees, 90, 0.1);
  ExpectNear(rim.point, {17, 7, 4}, 5e-3);

  const Feature back = FeatureNear(plate, {10, 10, 2}, {}, 0.01);
  EXPECT_EQ(back.kind, Kind::kFace);
  EXPECT_NEAR(back.area, 14 * 4, 1e-3);
  const Feature edge = FeatureNear(plate, {10, 10, 4}, {}, 0.1);
  EXPECT_EQ(edge.kind, Kind::kEdge);
  EXPECT_NEAR(edge.length, 14, 1e-4);
}

TEST(MeshFeaturesTest, PointsSnapOnlyToCorners) {
  const MeshPtr box = MakeBox({20, 30, 40});
  const MeshFeatures features(box);
  std::size_t top = 0;
  while (std::ranges::any_of(box->triangles()[top], [&](std::uint32_t vertex) {
    return box->vertices()[vertex].z < 40;
  })) {
    ++top;
  }
  const Feature place = features.PointAt(top, {9.9, 3, 40}, {}, 0.5);
  EXPECT_EQ(place.kind, Kind::kPoint);
  ExpectNear(place.point, {9.9, 3, 40});
  EXPECT_EQ(features.PointAt(top, {9.9, 14.9, 40}, {}, 0.5).kind, Kind::kCorner);
}

TEST(MeshFeaturesTest, WorksOnMeshesWithHolesAndFlatFaces) {
  // One triangle, one without area, and one that uses an edge a third time.
  const auto mesh = std::get<MeshPtr>(
      Mesh::Create({{0, 0, 0}, {10, 0, 0}, {0, 10, 0}, {5, 0, 0}, {0, 0, 9}, {0, 0, -9}},
                   {{0, 1, 2}, {0, 1, 3}, {1, 0, 4}, {1, 0, 5}, {2, 2, 1}}));
  const MeshFeatures features(mesh);
  for (std::size_t i = 0; i < mesh->triangles().size(); ++i) {
    for (const double reach : {0.0, 0.5, 100.0}) {
      const Feature feature = features.At(i, {1, 0, 0}, {}, reach);
      EXPECT_FALSE(feature.surface.empty());
    }
  }
}

// As files have them that were written with few digits, or made by a scanner.
MeshPtr Changed(const MeshPtr& mesh, double step, double noise) {
  std::vector<Vec3f> vertices(mesh->vertices().begin(), mesh->vertices().end());
  std::uint32_t random = 1;
  const auto change = [&](float value) {
    random = random * 1664525 + 1013904223;  // The same numbers everywhere.
    const double part = static_cast<double>(random >> 16U) / 65535 * 2 - 1;
    const double moved = value + part * noise;
    return static_cast<float>(step > 0 ? std::round(moved / step) * step : moved);
  };
  for (Vec3f& vertex : vertices) {
    vertex = {change(vertex.x), change(vertex.y), change(vertex.z)};
  }
  return std::get<MeshPtr>(
      Mesh::Create(std::move(vertices), {mesh->triangles().begin(), mesh->triangles().end()}));
}

TEST(MeshFeaturesTest, FindsHolesAndFacesInFilesWithFewDigits) {
  for (const double step : {0.001, 0.01, 0.05}) {
    const MeshPtr tube = Changed(Tube(30, 5, 12, 48), step, 0);
    const Feature hole = FeatureNear(tube, {2.4, 0.1, 6}, {}, 0.05);
    ASSERT_EQ(hole.kind, Kind::kRound) << step;
    EXPECT_TRUE(hole.uses_middle()) << step;
    EXPECT_TRUE(hole.is_hole);
    EXPECT_NEAR(hole.radius, 2.5, step);
    ExpectNear(hole.point, {0, 0, 6}, step);

    const Feature top = FeatureNear(tube, {9, 1, 12}, {}, 0.05);
    ASSERT_EQ(top.kind, Kind::kFace) << step;
    EXPECT_NEAR(top.area, std::numbers::pi * (225 - 6.25), 5);
  }
}

TEST(MeshFeaturesTest, FindsARoughFace) {
  // A grid of 40 × 40 squares that are all a little uneven.
  constexpr std::uint32_t kSquares = 40;
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  for (std::uint32_t y = 0; y <= kSquares; ++y) {
    for (std::uint32_t x = 0; x <= kSquares; ++x) {
      vertices.push_back({static_cast<float>(x), static_cast<float>(y), 0});
      if (x < kSquares && y < kSquares) {
        const std::uint32_t here = y * (kSquares + 1) + x;
        const std::uint32_t above = here + kSquares + 1;
        triangles.push_back({here, here + 1, above + 1});
        triangles.push_back({here, above + 1, above});
      }
    }
  }
  const MeshPtr sheet = Changed(std::get<MeshPtr>(Mesh::Create(vertices, triangles)), 0, 0.01);
  const Feature face = FeatureNear(sheet, {20.3, 20.4, 0}, {}, 0.05);
  ASSERT_EQ(face.kind, Kind::kFace);
  EXPECT_NEAR(face.area, 1600, 2);
  ExpectNear(face.direction, {0, 0, 1}, 1e-3);
}

}  // namespace
}  // namespace mulciber
