#ifndef MULCIBER_CORE_GEOMETRY_SURFACE_RAYS_H_
#define MULCIBER_CORE_GEOMETRY_SURFACE_RAYS_H_

#include "core/geometry/surface_finder.h"

namespace mulciber {

// What a straight line from a point goes through. Can be called from any thread.

// For a closed surface that faces out.
[[nodiscard]] bool IsInside(const SurfaceFinder& finder, const Vec3d& p);

// How far it is out of a solid in one direction, which has length 1. `limit` if it isn't nearer.
// Where the ray only comes in doesn't count, which it may do first at a place that is just outside.
[[nodiscard]] double DistanceOut(const SurfaceFinder& finder, const Vec3d& p,
                                 const Vec3d& direction, double limit);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SURFACE_RAYS_H_
