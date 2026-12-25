#ifndef MULCIBER_CORE_VIEW_CAMERA_H_
#define MULCIBER_CORE_VIEW_CAMERA_H_

#include "core/geometry/mesh.h"
#include "core/geometry/vector.h"

namespace mulciber {

struct Ray {
  Vec3d origin;
  Vec3d direction;  // Has length 1.
};

// Looks at a point from around it, with z always up.
struct Camera {
  Vec3d target;
  double distance_mm = 500;
  double azimuth_degrees = 30;    // 0 looks along +y, from the front. Grows counterclockwise.
  double elevation_degrees = 30;  // 90 looks straight down.
  double vertical_field_degrees = 35;

  Vec3d Position() const;

  // From the world to the camera, which looks along -z.
  Matrix4 ViewMatrix() const;

  // From the camera to OpenGL's clip space. Chooses the depth range so that everything within
  // `radius_mm` of the target is visible.
  Matrix4 ProjectionMatrix(double aspect_ratio, double radius_mm) const;

  // The line of sight through a point of the view. `x` and `y` go from 0 at the top left to 1.
  Ray RayThrough(double x, double y, double aspect_ratio) const;

  // Turns around `pivot`, which stays where it is in the view. Never tips over the top.
  void Orbit(double azimuth_change_degrees, double elevation_change_degrees, const Vec3d& pivot);

  // Moves sideways, so that `anchor` moves by this much in the view, measured as in RayThrough().
  void Pan(double x, double y, double aspect_ratio, const Vec3d& anchor);

  // Divides the distance to `anchor` by `factor`. It stays where it is in the view.
  void Zoom(double factor, const Vec3d& anchor);

  // Moves so that `bounds` fills the view, from the same direction.
  void FitTo(const Bounds& bounds, double aspect_ratio);
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_CAMERA_H_
