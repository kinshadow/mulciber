#ifndef MULCIBER_CORE_GEOMETRY_JOINED_VERTICES_H_
#define MULCIBER_CORE_GEOMETRY_JOINED_VERTICES_H_

#include <cstdint>
#include <span>
#include <vector>

#include "core/geometry/vector.h"

namespace mulciber {

// For each vertex, the number of the first one at the same position.
[[nodiscard]] std::vector<std::uint32_t> JoinVertices(std::span<const Vec3f> vertices);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_JOINED_VERTICES_H_
