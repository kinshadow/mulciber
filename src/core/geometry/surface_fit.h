#ifndef MULCIBER_CORE_GEOMETRY_SURFACE_FIT_H_
#define MULCIBER_CORE_GEOMETRY_SURFACE_FIT_H_

#include <optional>
#include <span>

#include "core/geometry/vector.h"

namespace mulciber {

// Planes and cylinders that go through many points as well as possible, for surfaces whose corners
// aren't exact.

struct FittedPlane {
  Vec3d point;
  Vec3d normal;  // Has length 1. Which way it points means nothing.

  double DistanceTo(const Vec3d& place) const { return Dot(place - point, normal); }
};
// Nothing if the points are on a line.
[[nodiscard]] std::optional<FittedPlane> FitPlane(std::span<const Vec3d> points);

struct FittedCylinder {
  Vec3d point;  // On the axis.
  Vec3d axis;   // Has length 1.
  double radius = 0;

  // From the axis to `place`, straight out.
  Vec3d Outward(const Vec3d& place) const {
    const Vec3d from_point = place - point;
    return from_point - axis * Dot(from_point, axis);
  }
  // Positive outside of it.
  double DistanceTo(const Vec3d& place) const { return Length(Outward(place)) - radius; }
};
// `axis` is about where the axis points. Nothing if the points don't tell where it is.
[[nodiscard]] std::optional<FittedCylinder> FitCylinder(std::span<const Vec3d> points,
                                                        const Vec3d& axis);

// The direction that is most nearly square to all of these. Longer ones count more. On the wall of
// a cylinder, the normals give the axis.
[[nodiscard]] Vec3d SquareToAll(std::span<const Vec3d> directions);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SURFACE_FIT_H_
