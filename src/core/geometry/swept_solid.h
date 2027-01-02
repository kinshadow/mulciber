#ifndef MULCIBER_CORE_GEOMETRY_SWEPT_SOLID_H_
#define MULCIBER_CORE_GEOMETRY_SWEPT_SOLID_H_

#include <cstddef>
#include <cstdint>
#include <span>
#include <variant>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/sides.h"
#include "core/geometry/solids.h"

namespace mulciber {

// A solid together with all that its surface sweeps over while it moves outward, or without what it
// sweeps over inward. Right for any distance, but slow for many faces.

struct Sweep {
  // The corners in the world, and the triangles, facing out. None may have no area.
  std::span<const Vec3d> places;
  std::span<const Triangle> triangles;
  std::span<const Vec3d> normals;  // Of each triangle, with length 1.
  std::span<const Side> across;    // From SideTable. Each edge has two sides.
  double distance_mm = 0;          // Inward if it is negative.
  Matrix4 to_result;               // Applied to the result.
  // Whether to find out where triangles come from. Without that, there are fewer.
  bool is_traced = false;
};

struct SweptSolid {
  MeshPtr mesh;  // Null if nothing is left.
  // For each triangle, the old one that it belongs to. Empty if it isn't traced.
  std::vector<std::uint32_t> sources;
};

[[nodiscard]] std::variant<SweptSolid, SolidError> MakeSweptSolid(const Sweep& sweep,
                                                                  SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SWEPT_SOLID_H_
