#ifndef MULCIBER_CORE_GEOMETRY_JOINED_VERTICES_H_
#define MULCIBER_CORE_GEOMETRY_JOINED_VERTICES_H_

#include <cstdint>
#include <span>
#include <vector>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/geometry/vector.h"

namespace mulciber {

// For each vertex, the number of the first one at the same position.
[[nodiscard]] std::vector<std::uint32_t> JoinVertices(std::span<const Vec3f> vertices);

// The same mesh with one vertex for each position, and triangles in the same order. Vertices that
// are no longer used stay, so that all keep their numbers. Null if that changes nothing, or if the
// mesh is closed as it is, in which case joining more could spoil it.
[[nodiscard]] MeshPtr WithJoinedVertices(const Mesh& mesh, MemoryBudget& memory);

// What that needs, with its result. It doesn't ask a budget.
[[nodiscard]] constexpr std::uint64_t EstimateJoining(std::uint64_t vertex_count) {
  return vertex_count * 5 * sizeof(std::uint32_t);
}

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_JOINED_VERTICES_H_
