#ifndef MULCIBER_CORE_GEOMETRY_FACE_GAPS_H_
#define MULCIBER_CORE_GEOMETRY_FACE_GAPS_H_

#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Solids that fill the space between two others, wherever flat faces of them look at each other and
// are no more than `largest_gap` apart. Each covers only what both faces cover, so that holes that
// meet stay open. They reach a little into both, so that merging all of them leaves no gap and no
// wall. Also found if the faces touch, but not where the solids overlap.
//
// Faces that lean toward each other by a few degrees count too, if all of their common part is near
// enough. Curved faces don't, except for flat pieces of them that are large.
[[nodiscard]] std::variant<std::vector<MeshPtr>, SolidError> FillFaceGaps(const Mesh& first,
                                                                          const Mesh& second,
                                                                          double largest_gap,
                                                                          SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_FACE_GAPS_H_
