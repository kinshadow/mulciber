#ifndef MULCIBER_CORE_VIEW_TILTED_PLANE_H_
#define MULCIBER_CORE_VIEW_TILTED_PLANE_H_

#include <array>

#include "core/geometry/mesh.h"
#include "core/geometry/vector.h"

namespace mulciber {

// A plane that the user moves and leans. It has an arrow on one side, which points up if it doesn't
// lean.
struct TiltedPlane {
  Vec3d point;
  double lean_back = 0;   // Degrees, from -90 to 90.
  double lean_right = 0;  // Degrees, from -180 to 180.

  // The z axis is the arrow, and the origin is `point`.
  Matrix4 Frame() const;
  // Uses the place and the z axis of `frame`.
  void SetFrame(const Matrix4& frame);

  // Has length 1.
  Vec3d Arrow() const { return Frame().TransformVector({0, 0, 1}); }
  // Keeps the plane where it is, if it goes through `point` already.
  void SetArrow(const Vec3d& arrow);

  // The corners of a square on the plane that goes all around `bounds`.
  std::array<Vec3d, 4> OutlineAround(const Bounds& bounds) const;

  friend bool operator==(const TiltedPlane&, const TiltedPlane&) = default;
};

// Takes away what is on the side that `normal` points to.
struct Cut {
  Vec3d point;
  Vec3d normal;  // Has length 1.

  // Positive for what is taken away.
  double HeightOf(const Vec3d& place) const { return Dot(normal, place - point); }

  friend bool operator==(const Cut&, const Cut&) = default;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_TILTED_PLANE_H_
