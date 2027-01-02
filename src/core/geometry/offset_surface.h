#ifndef MULCIBER_CORE_GEOMETRY_OFFSET_SURFACE_H_
#define MULCIBER_CORE_GEOMETRY_OFFSET_SURFACE_H_

#include <variant>
#include <vector>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/geometry/solids.h"
#include "core/geometry/triangle_source.h"

namespace mulciber {

// A solid that is larger or smaller by the same distance everywhere (DT14).

struct OffsetSurface {
  MeshPtr mesh;  // Where the old one was, and not in the world.
  // For each triangle, where it comes from. Empty if they are the same as before in the same order,
  // with only their corners moved.
  std::vector<TriangleSource> sources;
  // The most that a face is off at one of its corners. Where more than three faces meet, no place
  // may be right for all of them.
  double most_off_mm = 0;
  // What is nearer to the old surface than it should be, since there was too little room.
  double short_area_mm2 = 0;
};

enum class OffsetError {
  kNotSolid,
  kNothingLeft,
  kTangled,  // The surface crosses itself so often that no outside can be found.
  kFailed,
  kCanceled,
};

// Every flat face moves by this many millimeters in the world, outward if it is positive. Corners
// stay sharp. `to_world` is applied to the mesh first. What meets becomes one, and what is thinner
// than twice the distance goes. Unless `is_traced`, sources may say that triangles are new, and
// there may be fewer of them. Works on all processor cores. Throws std::bad_alloc.
[[nodiscard]] std::variant<OffsetSurface, OffsetError> MakeOffsetSurface(
    const Mesh& solid, const Matrix4& to_world, double distance_mm, MemoryBudget& memory,
    SolidProgress& progress, bool is_traced = true);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_OFFSET_SURFACE_H_
