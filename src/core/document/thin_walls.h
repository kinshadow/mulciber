#ifndef MULCIBER_CORE_DOCUMENT_THIN_WALLS_H_
#define MULCIBER_CORE_DOCUMENT_THIN_WALLS_H_

#include <optional>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/nearest.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Where an object is thinner than a limit (VI8). Measured straight through, to a surface that looks
// almost the other way. So the edge of a box isn't thin, and the edge of a knife is.
struct ThinWalls {
  // Both sides of each wall. Large triangles are divided to follow the border of what is thin.
  std::vector<Facet> places;
  double area_mm2 = 0;
  double thinnest_mm = 0;  // If there are places.
};

// Holes are taken away first. The places are where `to_place` puts them. Nothing if it was
// canceled. May take long, and can run in any thread.
[[nodiscard]] std::optional<ThinWalls> FindThinWalls(const Object& object, const Matrix4& to_place,
                                                     double limit_mm, SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_THIN_WALLS_H_
