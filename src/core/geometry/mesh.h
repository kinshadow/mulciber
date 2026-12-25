#ifndef MULCIBER_CORE_GEOMETRY_MESH_H_
#define MULCIBER_CORE_GEOMETRY_MESH_H_

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <variant>
#include <vector>

#include "core/geometry/vector.h"

namespace mulciber {

// Three vertex numbers, counterclockwise when seen from outside.
using Triangle = std::array<std::uint32_t, 3>;

struct Bounds {
  Vec3d minimum;
  Vec3d maximum;

  Vec3d center() const { return (minimum + maximum) * 0.5; }
  Vec3d size() const { return maximum - minimum; }
  Bounds MergedWith(const Bounds& other) const;
  // The bounds of this box after `matrix`.
  Bounds Transformed(const Matrix4& matrix) const;

  friend bool operator==(const Bounds&, const Bounds&) = default;
};

enum class MeshError {
  kEmpty,
  kIndexOutOfRange,
  kNotFinite,  // A position is infinite or not a number.
  kTooLarge,   // More vertices or indices than 32 bits can count.
};

// A list of triangles that never changes, so that threads, copies and undo steps can share it. It
// doesn't have to be a solid.
class Mesh {
 public:
  using CreateResult = std::variant<std::shared_ptr<const Mesh>, MeshError>;

  // Checks that every triangle refers to a vertex and every position is finite.
  [[nodiscard]] static CreateResult Create(std::vector<Vec3f> vertices,
                                           std::vector<Triangle> triangles);

  std::span<const Vec3f> vertices() const { return vertices_; }
  std::span<const Triangle> triangles() const { return triangles_; }
  // Never empty, since a mesh has at least one triangle.
  const Bounds& bounds() const { return bounds_; }
  // The exact bounds of this mesh after `matrix`. Looks at every vertex, unless the matrix keeps
  // boxes upright.
  Bounds BoundsAfter(const Matrix4& matrix) const;
  std::size_t size_bytes() const;

 private:
  Mesh(std::vector<Vec3f> vertices, std::vector<Triangle> triangles);

  std::vector<Vec3f> vertices_;
  std::vector<Triangle> triangles_;
  Bounds bounds_;
};

using MeshPtr = std::shared_ptr<const Mesh>;

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_MESH_H_
