#include "core/geometry/primitives.h"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <numbers>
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

}  // namespace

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
  std::vector<Vec3f> vertices;
  vertices.reserve(segments * (rings - 1) + 2);
  vertices.push_back({0, 0, 0});
  for (std::size_t ring = 1; ring < rings; ++ring) {
    const double polar = std::numbers::pi * static_cast<double>(ring) / static_cast<double>(rings);
    for (std::size_t segment = 0; segment < segments; ++segment) {
      const double around =
          2 * std::numbers::pi * static_cast<double>(segment) / static_cast<double>(segments);
      vertices.push_back(
          ToFloat({radius * std::sin(polar) * std::cos(around),
                   radius * std::sin(polar) * std::sin(around), radius * (1 - std::cos(polar))}));
    }
  }
  vertices.push_back(ToFloat({0, 0, 2 * radius}));

  const auto vertex = [segments](std::size_t ring, std::size_t segment) {
    return static_cast<std::uint32_t>(1 + (ring - 1) * segments + segment % segments);
  };
  const auto top = static_cast<std::uint32_t>(vertices.size() - 1);
  std::vector<Triangle> triangles;
  triangles.reserve(2 * segments * (rings - 1));
  for (std::size_t segment = 0; segment < segments; ++segment) {
    triangles.push_back({0, vertex(1, segment + 1), vertex(1, segment)});
  }
  for (std::size_t ring = 1; ring + 1 < rings; ++ring) {
    for (std::size_t segment = 0; segment < segments; ++segment) {
      const std::uint32_t a = vertex(ring, segment);
      const std::uint32_t b = vertex(ring, segment + 1);
      const std::uint32_t c = vertex(ring + 1, segment + 1);
      const std::uint32_t d = vertex(ring + 1, segment);
      triangles.push_back({a, b, c});
      triangles.push_back({a, c, d});
    }
  }
  for (std::size_t segment = 0; segment < segments; ++segment) {
    triangles.push_back({top, vertex(rings - 1, segment), vertex(rings - 1, segment + 1)});
  }
  return MustCreate(std::move(vertices), std::move(triangles));
}

}  // namespace mulciber
