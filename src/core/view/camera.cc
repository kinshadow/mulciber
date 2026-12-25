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

Ray Camera::RayThrough(double x, double y, double aspect_ratio) const {
  const double half_height = std::tan(Radians(vertical_field_degrees) / 2);
  const Vec3d in_view{(2 * x - 1) * half_height * aspect_ratio, (1 - 2 * y) * half_height, -1};
  // The view matrix only turns and moves, so this can't fail.
  const Matrix4 world_from_view = ViewMatrix().Inverse().value_or(Matrix4());
  return {Position(), Normalized(world_from_view.TransformVector(in_view))};
}

void Camera::Orbit(double azimuth_change_degrees, double elevation_change_degrees,
                   const Vec3d& pivot) {
  const Vec3d before = ViewMatrix().TransformPoint(pivot);
  azimuth_degrees = std::remainder(azimuth_degrees + azimuth_change_degrees, 360.0);
  elevation_degrees = std::clamp(elevation_degrees + elevation_change_degrees, -90.0, 90.0);
  const Matrix4 world_from_view = ViewMatrix().Inverse().value_or(Matrix4());
  target = target + (pivot - world_from_view.TransformPoint(before));
}

void Camera::Pan(double x, double y, double aspect_ratio, const Vec3d& anchor) {
  const double depth = std::max(-ViewMatrix().TransformPoint(anchor).z, distance_mm / 1000);
  const double view_height = 2 * depth * std::tan(Radians(vertical_field_degrees) / 2);
  const Matrix4 world_from_view = ViewMatrix().Inverse().value_or(Matrix4());
  target = target -
           world_from_view.TransformVector({x * view_height * aspect_ratio, -y * view_height, 0});
}

void Camera::Zoom(double factor, const Vec3d& anchor) {
  constexpr double kMinimumMm = 0.1;
  constexpr double kMaximumMm = 1e5;
  const double distance = std::clamp(distance_mm / factor, kMinimumMm, kMaximumMm);
  target = anchor + (target - anchor) * (distance / distance_mm);
  distance_mm = distance;
}

void Camera::FitTo(const Bounds& bounds, double aspect_ratio) {
  target = bounds.center();
  const double radius = std::max(Length(bounds.size()) / 2, 0.01);
  const double half_vertical = Radians(vertical_field_degrees) / 2;
  const double half_horizontal = std::atan(std::tan(half_vertical) * aspect_ratio);
  distance_mm = radius / std::sin(std::min(half_vertical, half_horizontal));
}

}  // namespace mulciber
