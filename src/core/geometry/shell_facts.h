#ifndef MULCIBER_CORE_GEOMETRY_SHELL_FACTS_H_
#define MULCIBER_CORE_GEOMETRY_SHELL_FACTS_H_

#include <cstddef>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/mesh_elements.h"
#include "core/geometry/vector.h"

namespace mulciber {

// What the user wants to know about one of the shells of a mesh.
struct ShellFacts {
  // Only known for closed ones.
  enum class Place {
    kOutside,
    kCavity,  // Inside another one, and facing inward, so that there is nothing in it.
    kInside,  // Inside another one, and facing outward, so that it changes nothing in print.
  };

  std::size_t triangle_count = 0;
  Bounds bounds;  // In the world.
  // Also in the world, and never negative. 0 unless the shell encloses something.
  double volume_mm3 = 0;

  std::size_t holes = 0;  // Outlines of edges with one triangle.
  // Shared by more than two triangles. Not where a shell that is closed there touches others.
  std::size_t crowded_edges = 0;
  std::size_t misfacing_edges = 0;  // Between triangles that face opposite ways.
  std::size_t duplicate_faces = 0;  // With the same corners as another triangle.
  bool is_inside_out = false;
  Place place = Place::kOutside;

  // The largest of width, depth and height.
  double LongestSide() const;
  bool is_faulty() const {
    return holes > 0 || crowded_edges > 0 || misfacing_edges > 0 || duplicate_faces > 0 ||
           is_inside_out;
  }
};

// For each shell, by its number in `elements`. `world` goes from the mesh to the world. Takes about
// as long as checking the mesh. Can be called from any thread.
[[nodiscard]] std::vector<ShellFacts> FindShellFacts(const MeshElements& elements,
                                                     const Matrix4& world);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SHELL_FACTS_H_
