#ifndef MULCIBER_UI_SHOWN_PLACES_H_
#define MULCIBER_UI_SHOWN_PLACES_H_

#include <array>
#include <optional>
#include <span>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/surface_finder.h"
#include "core/geometry/vector.h"

namespace mulciber {

// For tools that show places in the view, all in the world.

// Places that are marked, to move the camera to.
struct MarkedPlace {
  Bounds bounds;
  Vec3d facing;  // From where they are seen best.
};
// Nothing if there are none.
[[nodiscard]] std::optional<MarkedPlace> PlaceAround(std::span<const Facet> facets);

// The lines of an arrow. `way` has length 1.
[[nodiscard]] std::vector<std::array<Vec3d, 2>> ArrowLines(const Vec3d& start, const Vec3d& way,
                                                           double length);

}  // namespace mulciber

#endif  // MULCIBER_UI_SHOWN_PLACES_H_
