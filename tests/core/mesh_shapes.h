#ifndef MULCIBER_TESTS_CORE_MESH_SHAPES_H_
#define MULCIBER_TESTS_CORE_MESH_SHAPES_H_

#include <cstdint>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// Triangles that can be taken apart, for tests.
struct Shape {
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;

  void Add(const Shape& other) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    vertices.insert(vertices.end(), other.vertices.begin(), other.vertices.end());
    for (const Triangle& t : other.triangles) {
      triangles.push_back({t[0] + first, t[1] + first, t[2] + first});
    }
  }
  void TurnOver() {
    for (Triangle& t : triangles) {
      std::swap(t[1], t[2]);
    }
  }
  MeshPtr ToMesh() const { return std::get<MeshPtr>(Mesh::Create(vertices, triangles)); }
};

// From `low` to `high`. Triangles 0 and 1 are the bottom, 2 and 3 the top.
inline Shape BoxShape(const Vec3f& low, const Vec3f& high) {
  Shape result;
  for (int i = 0; i < 8; ++i) {
    result.vertices.push_back({(i & 1) != 0 ? high.x : low.x, (i & 2) != 0 ? high.y : low.y,
                               (i & 4) != 0 ? high.z : low.z});
  }
  result.triangles = {{0, 2, 3}, {0, 3, 1}, {4, 5, 7}, {4, 7, 6}, {0, 1, 5}, {0, 5, 4},
                      {1, 3, 7}, {1, 7, 5}, {3, 2, 6}, {3, 6, 7}, {2, 0, 4}, {2, 4, 6}};
  return result;
}

// Gives each triangle corners of its own, as STL files do.
inline Shape TakenApart(const Shape& shape) {
  Shape result;
  for (const Triangle& t : shape.triangles) {
    const auto first = static_cast<std::uint32_t>(result.vertices.size());
    for (const std::uint32_t corner : t) {
      result.vertices.push_back(shape.vertices[corner]);
    }
    result.triangles.push_back({first, first + 1, first + 2});
  }
  return result;
}

// What to try an operation on: the whole mesh, or every third triangle if it needs a selection.
inline MeshSelection SelectionFor(const MeshOperation& operation, const Mesh& mesh) {
  MeshSelection result;
  if (operation.info().needs_selection) {
    for (std::uint32_t i = 0; i < mesh.triangles().size(); i += 3) {
      result.triangles.push_back(i);
    }
  }
  return result;
}

// Coarse if there is a precision, since the tests run each operation hundreds of times.
inline OperationSettings SettingsFor(const MeshOperation& operation) {
  OperationSettings result;
  for (const SettingInfo& setting : operation.info().settings) {
    if (setting.id == "precision") {
      constexpr double kCoarseMm = 4;
      result[std::string(setting.id)] = kCoarseMm;
    }
  }
  return result;
}

inline double VolumeOf(const Mesh& mesh) {
  double volume = 0;
  const Vec3d middle = mesh.bounds().center();
  for (const Triangle& t : mesh.triangles()) {
    volume += Dot(ToDouble(mesh.vertices()[t[0]]) - middle,
                  Cross(ToDouble(mesh.vertices()[t[1]]) - middle,
                        ToDouble(mesh.vertices()[t[2]]) - middle)) /
              6;
  }
  return volume;
}

}  // namespace mulciber

#endif  // MULCIBER_TESTS_CORE_MESH_SHAPES_H_
