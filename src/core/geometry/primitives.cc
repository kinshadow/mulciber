#include "core/geometry/primitives.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <span>
#include <utility>
#include <variant>
#include <vector>

namespace mulciber {
namespace {

// For shapes that are valid by construction.
MeshPtr MustCreate(std::vector<Vec3f> vertices, std::vector<Triangle> triangles) {
  Mesh::CreateResult result = Mesh::Create(std::move(vertices), std::move(triangles));
  assert(std::holds_alternative<MeshPtr>(result));
  return std::get<MeshPtr>(std::move(result));
}

constexpr double kSmallestMm = 0.1;
constexpr double kLargestMm = 2000;
// Leaves a hole in the middle of a tube or torus, however thick it is.
constexpr double kSmallestRingMm = 1;
constexpr double kLargestShare = 0.49;
constexpr int kFewestSides = 3;
constexpr int kMostSides = 256;

bool IsRound(PrimitiveShape shape) {
  return shape == PrimitiveShape::kCylinder || shape == PrimitiveShape::kCone ||
         shape == PrimitiveShape::kSphere || shape == PrimitiveShape::kTorus ||
         shape == PrimitiveShape::kTube;
}

// A level ellipse. With a radius of 0 it is a single point.
struct Ring {
  double radius_x = 0;
  double radius_y = 0;
  double z = 0;
};

// Joins the rings, which go around the solid counterclockwise when seen with the axis at the left.
// Either the first and the last are points, or with `is_loop`, the last is joined to the first.
MeshPtr MakeTurned(std::span<const Ring> rings, std::size_t segments, bool is_loop) {
  std::vector<Vec3f> vertices;
  vertices.reserve(rings.size() * segments);
  std::vector<std::size_t> starts;
  starts.reserve(rings.size());
  for (const Ring& ring : rings) {
    starts.push_back(vertices.size());
    const std::size_t count = ring.radius_x > 0 ? segments : 1;
    for (std::size_t segment = 0; segment < count; ++segment) {
      const double around =
          2 * std::numbers::pi * static_cast<double>(segment) / static_cast<double>(segments);
      vertices.push_back(
          ToFloat({ring.radius_x * std::cos(around), ring.radius_y * std::sin(around), ring.z}));
    }
  }

  std::vector<Triangle> triangles;
  triangles.reserve(2 * rings.size() * segments);
  const std::size_t bands = is_loop ? rings.size() : rings.size() - 1;
  for (std::size_t band = 0; band < bands; ++band) {
    const std::size_t next = (band + 1) % rings.size();
    const auto vertex = [&](std::size_t ring, std::size_t segment) {
      return static_cast<std::uint32_t>(starts[ring] +
                                        (rings[ring].radius_x > 0 ? segment % segments : 0));
    };
    for (std::size_t segment = 0; segment < segments; ++segment) {
      const std::uint32_t a = vertex(band, segment);
      const std::uint32_t b = vertex(band, segment + 1);
      const std::uint32_t c = vertex(next, segment + 1);
      const std::uint32_t d = vertex(next, segment);
      if (a != b) {
        triangles.push_back({a, b, c != d ? c : d});
      }
      if (c != d) {
        triangles.push_back({a, c, d});
      }
    }
  }
  return MustCreate(std::move(vertices), std::move(triangles));
}

MeshPtr MakeEllipsoid(const Vec3d& size, std::size_t segments, std::size_t rings) {
  std::vector<Ring> levels;
  levels.reserve(rings + 1);
  levels.push_back({});
  for (std::size_t ring = 1; ring < rings; ++ring) {
    const double polar = std::numbers::pi * static_cast<double>(ring) / static_cast<double>(rings);
    levels.push_back({size.x / 2 * std::sin(polar), size.y / 2 * std::sin(polar),
                      size.z / 2 * (1 - std::cos(polar))});
  }
  levels.push_back({0, 0, size.z});
  return MakeTurned(levels, segments, false);
}

// `size.z` is how thick the ring is.
MeshPtr MakeTorus(const Vec3d& size, std::size_t segments) {
  const double radius = size.z / 2;
  const std::size_t count = std::max<std::size_t>(3, segments / 2);
  std::vector<Ring> levels;
  levels.reserve(count);
  for (std::size_t i = 0; i < count; ++i) {
    // Starts at the bottom, so that it stands on the plate with any number of sides.
    const double angle = 2 * std::numbers::pi * static_cast<double>(i) / static_cast<double>(count);
    const double outward = radius * std::sin(angle);
    levels.push_back({size.x / 2 - radius + outward, size.y / 2 - radius + outward,
                      radius * (1 - std::cos(angle))});
  }
  return MakeTurned(levels, segments, true);
}

MeshPtr MakePyramid(const Vec3d& size) {
  const double x = size.x / 2;
  const double y = size.y / 2;
  return MustCreate({ToFloat({-x, -y, 0}), ToFloat({x, -y, 0}), ToFloat({x, y, 0}),
                     ToFloat({-x, y, 0}), ToFloat({0, 0, size.z})},
                    {{0, 2, 1}, {0, 3, 2}, {0, 1, 4}, {1, 2, 4}, {2, 3, 4}, {3, 0, 4}});
}

// Rises from the front to the back.
MeshPtr MakeWedge(const Vec3d& size) {
  const double x = size.x / 2;
  const double y = size.y / 2;
  return MustCreate(
      {ToFloat({-x, -y, 0}), ToFloat({x, -y, 0}), ToFloat({x, y, 0}), ToFloat({-x, y, 0}),
       ToFloat({x, y, size.z}), ToFloat({-x, y, size.z})},
      {{0, 2, 1}, {0, 3, 2}, {0, 1, 4}, {0, 4, 5}, {2, 3, 5}, {2, 5, 4}, {1, 2, 4}, {3, 0, 5}});
}

// The top is above the middle of the triangle that it stands on.
MeshPtr MakeTetrahedron(const Vec3d& size) {
  const double x = size.x / 2;
  const double y = size.y / 2;
  return MustCreate({ToFloat({-x, -y, 0}), ToFloat({x, -y, 0}), ToFloat({0, y, 0}),
                     ToFloat({0, size.y / 3 - y, size.z})},
                    {{0, 2, 1}, {0, 1, 3}, {1, 2, 3}, {2, 0, 3}});
}

}  // namespace

Primitive DefaultPrimitive(PrimitiveShape shape) {
  constexpr double kSize = 20;
  const double root_of_3 = std::sqrt(3);
  Primitive result{shape, {kSize, kSize, kSize}, 0, IsRound(shape) ? 64 : 0};
  switch (shape) {
    case PrimitiveShape::kPrism:
      result.size.y = kSize * root_of_3 / 2;  // All sides are equal.
      break;
    case PrimitiveShape::kTetrahedron:  // All edges are equal.
      result.size.y = kSize * root_of_3 / 2;
      result.size.z = kSize * std::sqrt(2) / root_of_3;
      break;
    case PrimitiveShape::kTorus:
      result.size.z = 5;
      break;
    case PrimitiveShape::kTube:
      result.wall = 3;
      break;
    default:
      break;
  }
  return result;
}

Primitive Corrected(Primitive primitive) {
  const bool is_tube = primitive.shape == PrimitiveShape::kTube;
  const bool is_torus = primitive.shape == PrimitiveShape::kTorus;
  const double smallest = is_tube || is_torus ? kSmallestRingMm : kSmallestMm;
  Vec3d& size = primitive.size;
  size.x = std::clamp(size.x, smallest, kLargestMm);
  size.y = std::clamp(size.y, smallest, kLargestMm);
  const double thickest = std::min(size.x, size.y) * kLargestShare;
  size.z = std::clamp(size.z, kSmallestMm, is_torus ? thickest : kLargestMm);
  primitive.wall = is_tube ? std::clamp(primitive.wall, kSmallestMm, thickest) : 0;
  primitive.sides =
      IsRound(primitive.shape) ? std::clamp(primitive.sides, kFewestSides, kMostSides) : 0;
  return primitive;
}

bool IsValid(const Primitive& primitive) {
  const Vec3d& size = primitive.size;
  return std::isfinite(size.x) && std::isfinite(size.y) && std::isfinite(size.z) &&
         std::isfinite(primitive.wall) && Corrected(primitive) == primitive;
}

MeshPtr MakePrimitive(const Primitive& primitive) {
  assert(IsValid(primitive));
  const Vec3d& size = primitive.size;
  const double x = size.x / 2;
  const double y = size.y / 2;
  const auto sides = static_cast<std::size_t>(primitive.sides);
  switch (primitive.shape) {
    case PrimitiveShape::kCylinder:
      return MakeTurned(std::array<Ring, 4>{{{}, {x, y, 0}, {x, y, size.z}, {0, 0, size.z}}}, sides,
                        false);
    case PrimitiveShape::kCone:
      return MakeTurned(std::array<Ring, 3>{{{}, {x, y, 0}, {0, 0, size.z}}}, sides, false);
    case PrimitiveShape::kPyramid:
      return MakePyramid(size);
    case PrimitiveShape::kSphere:
      return MakeEllipsoid(size, sides, std::max<std::size_t>(2, sides / 2));
    case PrimitiveShape::kWedge:
      return MakeWedge(size);
    case PrimitiveShape::kPrism: {
      const double wide = y / std::sin(std::numbers::pi / 3);  // So that it fills size.y.
      return MakeTurned(std::array<Ring, 4>{{{}, {x, wide, 0}, {x, wide, size.z}, {0, 0, size.z}}},
                        6, false);
    }
    case PrimitiveShape::kTetrahedron:
      return MakeTetrahedron(size);
    case PrimitiveShape::kTorus:
      return MakeTorus(size, sides);
    case PrimitiveShape::kTube: {
      const double wall = primitive.wall;
      return MakeTurned(
          std::array<Ring, 4>{
              {{x, y, 0}, {x, y, size.z}, {x - wall, y - wall, size.z}, {x - wall, y - wall, 0}}},
          sides, true);
    }
    case PrimitiveShape::kBox:
      break;
  }
  return MakeBox(size);
}

MeshPtr MakeBox(const Vec3d& size) {
  assert(size.x > 0 && size.y > 0 && size.z > 0);
  std::vector<Vec3f> vertices;
  for (const double z : {0.0, size.z}) {
    vertices.push_back(ToFloat({-size.x / 2, -size.y / 2, z}));
    vertices.push_back(ToFloat({size.x / 2, -size.y / 2, z}));
    vertices.push_back(ToFloat({size.x / 2, size.y / 2, z}));
    vertices.push_back(ToFloat({-size.x / 2, size.y / 2, z}));
  }
  return MustCreate(std::move(vertices), {{0, 2, 1},
                                          {0, 3, 2},
                                          {4, 5, 6},
                                          {4, 6, 7},
                                          {0, 1, 5},
                                          {0, 5, 4},
                                          {1, 2, 6},
                                          {1, 6, 5},
                                          {2, 3, 7},
                                          {2, 7, 6},
                                          {3, 0, 4},
                                          {3, 4, 7}});
}

MeshPtr MakeSphere(double radius, std::size_t segments, std::size_t rings) {
  assert(radius > 0 && segments >= 3 && rings >= 2);
  return MakeEllipsoid(Vec3d{2, 2, 2} * radius, segments, rings);
}

}  // namespace mulciber
