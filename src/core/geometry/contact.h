#ifndef MULCIBER_CORE_GEOMETRY_CONTACT_H_
#define MULCIBER_CORE_GEOMETRY_CONTACT_H_

#include <optional>
#include <span>

#include "core/geometry/nearest.h"
#include "core/geometry/vector.h"

namespace mulciber {

// How far `moving` can go in `direction`, which has length 1, until it touches `still`. 0 if it
// touches already, and nothing if it never does. Corners go counterclockwise when seen from
// outside. What `moving` is already inside of doesn't stop it, and neither does something that it
// only slides along.
[[nodiscard]] std::optional<double> DistanceUntilContact(std::span<const Facet> moving,
                                                         std::span<const Facet> still,
                                                         const Vec3d& direction);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_CONTACT_H_
