#ifndef MULCIBER_CORE_GEOMETRY_CAVITY_H_
#define MULCIBER_CORE_GEOMETRY_CAVITY_H_

#include <cstdint>
#include <variant>

#include "core/geometry/mesh.h"
#include "core/geometry/solids.h"

namespace mulciber {

// The space inside a solid that is farther than a wall from its surface (ME3).

struct Cavity {
  MeshPtr mesh;  // One or more closed shells that face out, and those of islands in them.
  double volume_mm3 = 0;
  double solid_volume_mm3 = 0;  // Before it was hollow.
  // Walls are at most about this much thinner. In sharp corners they may be thicker by more.
  double precision_mm = 0;
};

enum class CavityError {
  kNotSolid,
  kNoRoom,  // The walls take it all, or leave only spaces that are smaller than they are thick.
  kFailed,  // Such as running out of memory.
  kCanceled,
};

// `solid` must be closed, face out and not cross itself. The wall must be positive. Works on all
// processor cores and may take long.
[[nodiscard]] std::variant<Cavity, CavityError> MakeCavity(const Mesh& solid, double wall_mm,
                                                           SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_CAVITY_H_
