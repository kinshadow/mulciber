#ifndef MULCIBER_CORE_DOCUMENT_WORK_PLANE_H_
#define MULCIBER_CORE_DOCUMENT_WORK_PLANE_H_

#include "core/document/document.h"
#include "core/geometry/mesh.h"
#include "core/geometry/vector.h"

namespace mulciber {

// A plane to work on instead of the ground (DT11). Frames go from the plane, where z points out of
// it, to the world. Their axes have length 1.
struct WorkPlane {
  Matrix4 start;  // A flat face or the ground, before the numbers below.
  double height_mm = 0;
  double turn_degrees = 0;  // Around the direction of the plane.
  // Then around its own axes.
  double lean_x_degrees = 0;
  double lean_y_degrees = 0;

  Matrix4 Frame() const;

  friend bool operator==(const WorkPlane&, const WorkPlane&) = default;
};

// On a face that looks in the direction `normal`, which has length 1. Its x axis is level. The y
// axis goes up, or to the back if the face looks up or down.
[[nodiscard]] Matrix4 FrameOnFace(const Vec3d& point, const Vec3d& normal);

// Where to put something new with these bounds: standing on the plane at its origin, or beside what
// already stands there.
[[nodiscard]] Instance PlaceOnPlane(const Scene& scene, const Bounds& bounds, const Matrix4& plane);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_WORK_PLANE_H_
