#ifndef MULCIBER_CORE_GEOMETRY_MESH_CHECK_H_
#define MULCIBER_CORE_GEOMETRY_MESH_CHECK_H_

#include <array>
#include <cstddef>
#include <vector>

#include "core/geometry/mesh.h"

namespace mulciber {

// What is wrong with a mesh, if anything.
struct MeshReport {
  // Edges with a face on one side only, in the order in which they follow each other.
  struct Hole {
    std::vector<Vec3f> outline;
    bool is_loop = true;  // The last point is joined to the first. False near other faults.

    double LengthMm() const;
  };

  std::vector<Hole> holes;                          // The longest first.
  std::vector<std::array<Vec3f, 2>> crowded_edges;  // Shared by more than two faces.
  std::size_t misfacing_edges = 0;                  // Between faces that face opposite ways.
  bool is_inside_out = false;                       // Only looked for if nothing above is wrong.
  std::size_t duplicate_faces = 0;                  // Faces with the same corners as another.
  std::size_t flat_faces = 0;                       // Faces without area.

  // True if this mesh encloses a space. Flat faces do no harm to that.
  bool is_solid() const {
    return holes.empty() && crowded_edges.empty() && misfacing_edges == 0 && !is_inside_out &&
           duplicate_faces == 0;
  }
};

// Looks for faults. Corners at the same position count as joined, as they must for STL. Doesn't
// look for surfaces that cross each other yet. Can be called from any thread.
[[nodiscard]] MeshReport CheckMesh(const Mesh& mesh);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_MESH_CHECK_H_
