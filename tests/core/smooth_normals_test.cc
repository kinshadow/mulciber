#include "core/view/smooth_normals.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <variant>

#include "core/document/surface_colors.h"
#include "core/geometry/primitives.h"
#include "core/view/colored_surface.h"

namespace mulciber {
namespace {

Vec3d DirectionOf(const PackedNormal& normal) {
  return {(normal[0] - 127) / 127.0, (normal[1] - 127) / 127.0, (normal[2] - 127) / 127.0};
}

MeshPtr WithoutSharedVertices(const Mesh& mesh) {
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  for (const Triangle& triangle : mesh.triangles()) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (const std::uint32_t corner : triangle) {
      vertices.push_back(mesh.vertices()[corner]);
    }
    triangles.push_back({first, first + 1, first + 2});
  }
  return std::get<MeshPtr>(Mesh::Create(vertices, triangles));
}

MeshPtr Ball() { return MakePrimitive(DefaultPrimitive(PrimitiveShape::kSphere)); }

TEST(SmoothNormalsTest, DirectionsOfABallPointAwayFromItsMiddle) {
  const MeshPtr ball = Ball();
  const Vec3d middle = ball->bounds().center();
  const SmoothNormals normals = MakeSmoothNormals(*ball);
  ASSERT_EQ(normals.size(), ball->triangles().size());
  for (std::size_t i = 0; i < normals.size(); ++i) {
    for (std::size_t side = 0; side < 3; ++side) {
      const Vec3d out = ToDouble(ball->vertices()[ball->triangles()[i].at(side)]) - middle;
      EXPECT_GT(Dot(DirectionOf(normals[i].at(side)), out) / Length(out), 0.98);
    }
  }
  // Nothing is sharp, so no vertex needs a copy.
  const ShadedSurface surface = MakeShadedSurface(*ball, normals);
  EXPECT_EQ(surface.vertices.size(), ball->vertices().size());
}

TEST(SmoothNormalsTest, SharingVerticesMakesNoDifference) {
  const MeshPtr ball = Ball();
  EXPECT_EQ(MakeSmoothNormals(*ball), MakeSmoothNormals(*WithoutSharedVertices(*ball)));
}

TEST(SmoothNormalsTest, SharpEdgesStaySharp) {
  const MeshPtr box = MakeBox({10, 20, 30});
  const SmoothNormals normals = MakeSmoothNormals(*box);
  for (const auto& corners : normals) {
    EXPECT_EQ(corners[0], corners[1]);
    EXPECT_EQ(corners[0], corners[2]);
    // Along an axis.
    EXPECT_EQ(std::ranges::count(corners[0], 127), 2);
  }
  // Three directions at each of the 8 corners. Those of the mesh stay where they were.
  const ShadedSurface surface = MakeShadedSurface(*box, normals);
  EXPECT_EQ(surface.vertices.size(), 24U);
  for (std::size_t i = 0; i < box->vertices().size(); ++i) {
    EXPECT_EQ(surface.vertices[i].position, box->vertices()[i]);
  }
  for (std::size_t i = 0; i < normals.size(); ++i) {
    for (std::size_t side = 0; side < 3; ++side) {
      const ShadedVertex& vertex = surface.vertices[surface.triangles[i].at(side)];
      EXPECT_EQ(vertex.normal, normals[i].at(side));
      EXPECT_EQ(vertex.position, box->vertices()[box->triangles()[i].at(side)]);
    }
  }
}

TEST(SmoothNormalsTest, TrianglesWithoutAnAreaAreLeftFlat) {
  const auto mesh = std::get<MeshPtr>(
      Mesh::Create({{0, 0, 0}, {1, 0, 0}, {2, 0, 0}, {0, 1, 0}}, {{0, 1, 2}, {0, 2, 3}}));
  const SmoothNormals normals = MakeSmoothNormals(*mesh);
  EXPECT_EQ(normals[0][1], PackedNormal());
  EXPECT_EQ(normals[1][0], Pack({0, 0, 1}));
}

TEST(SmoothNormalsTest, ColoredSurfacesGetThemToo) {
  const MeshPtr box = MakeBox({10, 20, 30});
  const SmoothNormals normals = MakeSmoothNormals(*box);
  SurfaceColors colors;
  const Color base{1, 2, 3, 255};
  EXPECT_EQ(MakeColoredSurface(*box, colors, {}, base).vertices.size(), 8U);
  EXPECT_EQ(MakeColoredSurface(*box, colors, {}, base, &normals).vertices.size(), 24U);
}

TEST(SmoothNormalsTest, MixesByHowNearTheCornersAre) {
  const std::array<PackedNormal, 3> corners = {Pack({1, 0, 0}), Pack({0, 1, 0}), Pack({0, 0, 1})};
  EXPECT_EQ(MixedNormal(corners, {5, 0, 0}), corners[0]);
  EXPECT_EQ(MixedNormal(corners, {2, 2, 0}), Pack({1, 1, 0}));
  EXPECT_EQ(MixedNormal({}, {1, 1, 1}), PackedNormal());
}

}  // namespace
}  // namespace mulciber
