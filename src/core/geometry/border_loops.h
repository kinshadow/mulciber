#ifndef MULCIBER_CORE_GEOMETRY_BORDER_LOOPS_H_
#define MULCIBER_CORE_GEOMETRY_BORDER_LOOPS_H_

#include <cstdint>
#include <span>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

// Edges with a triangle on one side only, one after the other until the first corner comes again.
struct BorderLoop {
  std::vector<std::uint32_t> corners;    // In the order in which the triangles go around.
  std::vector<std::uint32_t> triangles;  // Beside the edge from each corner to the next.
};

// All around a surface and its openings. Corners at the same place must have the same number.
[[nodiscard]] std::vector<BorderLoop> BorderLoops(std::span<const Triangle> triangles);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_BORDER_LOOPS_H_
