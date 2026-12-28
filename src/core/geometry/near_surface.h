#ifndef MULCIBER_CORE_GEOMETRY_NEAR_SURFACE_H_
#define MULCIBER_CORE_GEOMETRY_NEAR_SURFACE_H_

#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "core/geometry/nearest.h"

namespace mulciber {

struct NearSurface {
  std::vector<Facet> facets;
  bool has_more = false;  // There were too many, so the search was ended.
};

struct NearSurfaceOptions {
  double distance_mm = 0;
  // How exactly the border of the area is found.
  double border_mm = 0.1;
  std::size_t most_facets = 100'000;
  // Asked now and then, and may be empty.
  std::function<bool()> should_stop = {};
};

// The parts of `surface` that are no farther than a distance from `other`. Facets are divided where
// the border goes through them. Nothing if it was stopped. Can be called from any thread.
[[nodiscard]] std::optional<NearSurface> FindNearSurface(std::span<const Facet> surface,
                                                         std::span<const Facet> other,
                                                         const NearSurfaceOptions& options);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_NEAR_SURFACE_H_
