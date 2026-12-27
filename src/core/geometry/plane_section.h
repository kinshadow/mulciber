#ifndef MULCIBER_CORE_GEOMETRY_PLANE_SECTION_H_
#define MULCIBER_CORE_GEOMETRY_PLANE_SECTION_H_

#include <array>
#include <optional>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/vector.h"

namespace mulciber {

// A plane as a mesh sees it. What is on it has this height along `normal`, whose length can be
// anything but 0.
struct MeshPlane {
  Vec3d normal;
  double height = 0;

  double HeightOf(const Vec3f& vertex) const { return Dot(normal, ToDouble(vertex)) - height; }
};

// The plane through `point`, square to `normal`, for a mesh that is placed with `world`. Nothing if
// `world` makes everything flat.
[[nodiscard]] std::optional<MeshPlane> PlaneForMesh(const Matrix4& world, const Vec3d& point,
                                                    const Vec3d& normal);

struct PlaneSides {
  bool has_above = false;
  bool has_below = false;

  bool is_cut() const { return has_above && has_below; }
};

// On which sides of a plane there is something. What only touches it isn't on the other side.
[[nodiscard]] PlaneSides SidesOf(const Mesh& mesh, const MeshPlane& plane);

// Where a plane meets the surface of a mesh. Lines are in no order. If a face lies on the plane,
// these go around it, if there is something below.
[[nodiscard]] std::vector<std::array<Vec3d, 2>> SectionLines(const Mesh& mesh,
                                                             const MeshPlane& plane);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_PLANE_SECTION_H_
