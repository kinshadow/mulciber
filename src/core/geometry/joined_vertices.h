#ifndef MULCIBER_CORE_GEOMETRY_JOINED_VERTICES_H_
#define MULCIBER_CORE_GEOMETRY_JOINED_VERTICES_H_

#include <cstdint>
#include <span>
#include <vector>

#include "core/geometry/vector.h"

namespace mulciber {

// For each vertex, the number of the first one at the same position.
[[nodiscard]] std::vector<std::uint32_t> JoinVertices(std::span<const Vec3f> vertices);

// What that needs, with its result. It doesn't ask a budget.
[[nodiscard]] constexpr std::uint64_t EstimateJoining(std::uint64_t vertex_count) {
  return vertex_count * 5 * sizeof(std::uint32_t);
}

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_JOINED_VERTICES_H_
