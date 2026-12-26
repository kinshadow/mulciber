#ifndef MULCIBER_CORE_GEOMETRY_PIECES_H_
#define MULCIBER_CORE_GEOMETRY_PIECES_H_

#include <cstdint>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

struct MeshPiece {
  MeshPtr mesh;
  std::vector<std::uint32_t> triangles;  // Which ones of the whole mesh, in the same order.
};

// The parts of a mesh that don't touch each other. Triangles touch if they have a corner at the
// same place. A cavity belongs to what is around it. A mesh in one piece gives only that one, as it
// is.
[[nodiscard]] std::vector<MeshPiece> SeparatePieces(const MeshPtr& mesh);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_PIECES_H_
