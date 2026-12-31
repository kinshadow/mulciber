#ifndef MULCIBER_CORE_MESH_OPS_RESOLVE_INTERSECTIONS_TIDY_CUTS_H_
#define MULCIBER_CORE_MESH_OPS_RESOLVE_INTERSECTIONS_TIDY_CUTS_H_

#include <span>

#include "core/mesh_ops/resolve_intersections/self_crossings.h"

namespace mulciber {

// Removes what cutting leaves too small for the numbers of a file: new points that are nearer than
// `tolerance_mm` to another one are joined with it, if that keeps the surface whole. Then gives
// each pair of triangles an edge of its own, where cutting has put four on one.
void TidyCuts(std::span<const Vec3f> old_vertices, double tolerance_mm, OuterSurface& surface);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_RESOLVE_INTERSECTIONS_TIDY_CUTS_H_
