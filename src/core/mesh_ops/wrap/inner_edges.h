#ifndef MULCIBER_CORE_MESH_OPS_WRAP_INNER_EDGES_H_
#define MULCIBER_CORE_MESH_OPS_WRAP_INNER_EDGES_H_

#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/surface_finder.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// What a vertex of a skin lies on.
struct Footing {
  Vec3d place;
  Vec3d normal;           // Away from the surface, with length 1.
  bool is_known = false;  // False where it isn't on the surface, as over a gap.
};

// A skin that shrinks onto a surface doesn't reach into an edge that goes inward, such as where a
// wall meets a floor. Its last triangles go straight from one side to the other, which leaves a
// ragged bevel. This puts a vertex into each of them, where the two sides meet, and turns the
// edges between these, so that they follow the edge of the surface.
//
// `footings` has one for each vertex. The skin stays closed. Returns where each new vertex, which
// are the last ones, would be on the bevel.
std::vector<Vec3f> ReachIntoEdges(std::vector<Vec3f>& vertices, std::vector<Triangle>& triangles,
                                  const std::vector<Footing>& footings,
                                  const SurfaceFinder& surface, double step,
                                  OperationContext& context);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_WRAP_INNER_EDGES_H_
