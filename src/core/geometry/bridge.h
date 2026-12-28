#ifndef MULCIBER_CORE_GEOMETRY_BRIDGE_H_
#define MULCIBER_CORE_GEOMETRY_BRIDGE_H_

#include <optional>
#include <span>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/vector.h"

namespace mulciber {

// The band of triangles with the smallest area that closes the gap between two openings.
//
// Each outline has the corners of one opening, in the order in which the triangles beside it go
// around: the edge from one corner to the next is in such a triangle. So outlines of openings that
// look at each other run opposite ways. They may have different shapes and numbers of corners. The
// triangles number the corners of `first` and then those of `second`, and use every edge once.
//
// The band can still cross itself or the surfaces, which has to be checked. Nothing if an outline
// has fewer than three corners, or if both are too long to be compared (`kMaxBridgeCells`).
[[nodiscard]] std::optional<std::vector<Triangle>> BridgeOutlines(std::span<const Vec3d> first,
                                                                  std::span<const Vec3d> second);

// The most that the numbers of corners may give when multiplied. Needs two bytes for each.
inline constexpr std::size_t kMaxBridgeCells = 64'000'000;

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_BRIDGE_H_
