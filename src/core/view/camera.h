#ifndef MULCIBER_CORE_VIEW_CAMERA_H_
#define MULCIBER_CORE_VIEW_CAMERA_H_

#include <optional>

#include "core/geometry/mesh.h"
#include "core/geometry/vector.h"
#include "core/view/view_style.h"

namespace mulciber {

struct Ray {
  Vec3d origin;
  Vec3d direction;  // Has length 1.
};

// A place in the view. Both go from 0 at the top left to 1.
struct ViewPoint {
  double x = 0;
  double y = 0;
};

// Looks at a point from around it, with z always up.
struct Camera {
  Vec3d target;
  double distance_mm = 500;
  double azimuth_degrees = 30;    // 0 looks along +y, from the front. Grows counterclockwise.
  double elevation_degrees = 30;  // 90 looks straight down.
  // For an orthographic view, this and the distance give the height of what is seen: as much as in
  // perspective at the target. So the target has the same size in both.
  double vertical_field_degrees = 35;
  Projection projection = Projection::kPerspective;

  friend bool operator==(const Camera&, const Camera&) = default;

  Vec3d Position() const;

  // From the world to the camera, which looks along -z.
  Matrix4 ViewMatrix() const;

  // From the camera to OpenGL's clip space. Chooses the depth range so that everything within
  // `radius_mm` of the target is visible.
  Matrix4 ProjectionMatrix(double aspect_ratio, double radius_mm) const;

  // The line of sight through a point of the view. `x` and `y` go from 0 at the top left to 1.
  // Starts at the camera, or for an orthographic view, in front of everything.
  Ray RayThrough(double x, double y, double aspect_ratio) const;

  // Where a point is in the view, measured in the same way. Nothing if it is behind the camera.
  // `in_view` is in the coordinates that ViewMatrix() gives.
  std::optional<ViewPoint> Seen(const Vec3d& in_view, double aspect_ratio) const;

  // The point on `ray` that is as far away as the target.
  Vec3d AtTargetDepth(const Ray& ray) const;

  // Turns around `pivot`, which stays where it is in the view. Never tips over the top.
  void Orbit(double azimuth_change_degrees, double elevation_change_degrees, const Vec3d& pivot);

  // Moves sideways, so that `anchor` moves by this much in the view, measured as in RayThrough().
  void Pan(double x, double y, double aspect_ratio, const Vec3d& anchor);

  // Divides the distance to `anchor` by `factor`. It stays where it is in the view.
  void Zoom(double factor, const Vec3d& anchor);

  // Looks from another side if a surface that faces this way would be seen from behind, or almost.
  // Changes nothing if that is zero. Follow it with FitTo().
  void TurnToSee(const Vec3d& facing);

  // Looks straight at a plane that faces this way. `right` says what is to the right on a plane
  // that faces up or down. The others have the top of the world at the top.
  void LookStraightAt(const Vec3d& facing, const Vec3d& right);

  // Moves so that `bounds` fills the view, from the same direction.
  void FitTo(const Bounds& bounds, double aspect_ratio);
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_CAMERA_H_
