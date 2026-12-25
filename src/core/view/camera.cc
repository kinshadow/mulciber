#include "core/view/camera.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace mulciber {
namespace {

double Radians(double degrees) { return degrees * std::numbers::pi / 180; }

}  // namespace

Vec3d Camera::Position() const {
  const double azimuth = Radians(azimuth_degrees);
  const double elevation = Radians(elevation_degrees);
  const Vec3d direction{std::cos(elevation) * std::sin(azimuth),
                        -std::cos(elevation) * std::cos(azimuth), std::sin(elevation)};
  return target + direction * distance_mm;
}

Matrix4 Camera::ViewMatrix() const {
  const double azimuth = Radians(azimuth_degrees);
  const Vec3d position = Position();
  const Vec3d back = Normalized(position - target);
  // Taken from the angle, not from the direction, so that it is defined when looking straight down.
  const Vec3d right{std::cos(azimuth), std::sin(azimuth), 0};
  const Vec3d up = Cross(back, right);

  Matrix4 result;
  std::size_t row = 0;
  for (const Vec3d& axis : {right, up, back}) {
    result.at(row, 0) = axis.x;
    result.at(row, 1) = axis.y;
    result.at(row, 2) = axis.z;
    result.at(row, 3) = -Dot(axis, position);
    ++row;
  }
  return result;
}

Matrix4 Camera::ProjectionMatrix(double aspect_ratio, double radius_mm) const {
  const double far_plane = distance_mm + radius_mm;
  // Depth loses precision if the near plane is too close.
  const double near_plane = std::max(distance_mm - radius_mm, far_plane / 1000);
  const double scale = 1 / std::tan(Radians(vertical_field_degrees) / 2);

  Matrix4 result;
  result.at(0, 0) = scale / aspect_ratio;
  result.at(1, 1) = scale;
  result.at(2, 2) = (far_plane + near_plane) / (near_plane - far_plane);
  result.at(2, 3) = 2 * far_plane * near_plane / (near_plane - far_plane);
  result.at(3, 2) = -1;
  result.at(3, 3) = 0;
  return result;
}

void Camera::FitTo(const Bounds& bounds, double aspect_ratio) {
  target = bounds.center();
  const double radius = std::max(Length(bounds.size()) / 2, 0.01);
  const double half_vertical = Radians(vertical_field_degrees) / 2;
  const double half_horizontal = std::atan(std::tan(half_vertical) * aspect_ratio);
  distance_mm = radius / std::sin(std::min(half_vertical, half_horizontal));
}

}  // namespace mulciber
