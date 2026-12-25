#ifndef MULCIBER_CORE_GEOMETRY_MESH_EDGES_H_
#define MULCIBER_CORE_GEOMETRY_MESH_EDGES_H_

#include <array>
#include <cstdint>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

// The two vertex numbers of every edge, the smaller one first. An edge that several triangles share
// is there once.
[[nodiscard]] std::vector<std::array<std::uint32_t, 2>> MeshEdges(const Mesh& mesh);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_MESH_EDGES_H_
