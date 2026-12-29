#ifndef MULCIBER_CORE_GEOMETRY_EXTRUDE_DOWN_H_
#define MULCIBER_CORE_GEOMETRY_EXTRUDE_DOWN_H_

#include <variant>

#include "core/geometry/mesh.h"
#include "core/geometry/solids.h"
#include "core/geometry/vector.h"

namespace mulciber {

struct ExtrudedDown {
  enum class Kind {
    kSame,  // Nothing is at this height or below it.
    kChanged,
    kGone,  // All of it was below.
  };
  Kind kind = Kind::kSame;
  // Only for kChanged. Not in the world, but where the mesh was. New triangles have the mesh number
  // 1 in the origins, and those from before have 0.
  SolidMesh mesh;
};

// Removes what is below a height, and goes straight down from the outline there to the ground
// (ME6). `world` is applied to the mesh first, and up is along z after that. Flat faces that look
// down at just this height belong to the outline.
//
// The mesh must be a solid if it is cut. Can be called from any thread.
[[nodiscard]] std::variant<ExtrudedDown, SolidError> ExtrudeDown(const MeshPtr& mesh,
                                                                 const Matrix4& world,
                                                                 double height_mm, double ground_mm,
                                                                 SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_EXTRUDE_DOWN_H_
