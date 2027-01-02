#include "core/view/camera.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace mulciber {
namespace {

double Radians(double degrees) { return degrees * std::numbers::pi / 180; }
double Degrees(double radians) { return radians * 180 / std::numbers::pi; }

// Half the height of what is seen at a distance of 1.
double HalfHeight(const Camera& camera) {
  return std::tan(Radians(camera.vertical_field_degrees) / 2);
}

// How far away a point counts as, for its size in the view.
double DepthOf(const Camera& camera, const Vec3d& in_view) {
  return camera.projection == Projection::kOrthographic ? camera.distance_mm : -in_view.z;
}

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
  if (projection == Projection::kOrthographic) {
    // Nothing is cut off, however near it is.
    const double front_plane = distance_mm - radius_mm;
    const double half_height = distance_mm * HalfHeight(*this);
    Matrix4 result;
    result.at(0, 0) = 1 / (half_height * aspect_ratio);
    result.at(1, 1) = 1 / half_height;
    result.at(2, 2) = -2 / (far_plane - front_plane);
    result.at(2, 3) = -(far_plane + front_plane) / (far_plane - front_plane);
    return result;
  }
  // Depth loses precision if the near plane is too close. But something large far away must not cut
  // off what is near the target.
  const double near_plane =
      std::max(distance_mm - radius_mm, std::min(far_plane / 1000, distance_mm / 20));
  const double scale = 1 / HalfHeight(*this);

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
  const double half_height = HalfHeight(*this);
  const Vec3d in_view{(2 * x - 1) * half_height * aspect_ratio, (1 - 2 * y) * half_height, -1};
  // The view matrix only turns and moves, so this can't fail.
  const Matrix4 world_from_view = ViewMatrix().Inverse().value_or(Matrix4());
  if (projection == Projection::kOrthographic) {
    // Farther than anything that is drawn, and near enough for exact results.
    constexpr double kFarAwayMm = 1e7;
    return {world_from_view.TransformPoint(
                {in_view.x * distance_mm, in_view.y * distance_mm, kFarAwayMm}),
            world_from_view.TransformVector({0, 0, -1})};
  }
  return {Position(), Normalized(world_from_view.TransformVector(in_view))};
}

std::optional<ViewPoint> Camera::Seen(const Vec3d& in_view, double aspect_ratio) const {
  const double depth = DepthOf(*this, in_view);
  if (depth <= 0) {
    return std::nullopt;
  }
  const double half_height = depth * HalfHeight(*this);
  return ViewPoint{(in_view.x / (half_height * aspect_ratio) + 1) / 2,
                   (1 - in_view.y / half_height) / 2};
}

Vec3d Camera::AtTargetDepth(const Ray& ray) const {
  const Vec3d forward = Normalized(target - Position());
  return ray.origin +
         ray.direction * (Dot(target - ray.origin, forward) / Dot(ray.direction, forward));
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
  const double depth =
      std::max(DepthOf(*this, ViewMatrix().TransformPoint(anchor)), distance_mm / 1000);
  const double view_height = 2 * depth * HalfHeight(*this);
  const Matrix4 world_from_view = ViewMatrix().Inverse().value_or(Matrix4());
  target = target -
           world_from_view.TransformVector({x * view_height * aspect_ratio, -y * view_height, 0});
}

void Camera::Zoom(double factor, const Vec3d& anchor) {
  constexpr double kMinimumMm = 0.1;
  constexpr double kMaximumMm = 1e6;
  const double distance = std::clamp(distance_mm / factor, kMinimumMm, kMaximumMm);
  target = anchor + (target - anchor) * (distance / distance_mm);
  distance_mm = distance;
}

void Camera::TurnToSee(const Vec3d& facing) {
  const double length = Length(facing);
  constexpr double kLeastCosine = 0.35;  // About 20 degrees above the surface.
  if (!(length > 0) ||
      Dot(facing * (1 / length), Normalized(Position() - target)) >= kLeastCosine) {
    return;
  }
  const Vec3d way = facing * (1 / length);
  const double level = std::hypot(way.x, way.y);
  // A bit from the side, so that the shape is seen too.
  constexpr double kAside = 25;
  if (level > 1e-3) {
    azimuth_degrees = Degrees(std::atan2(way.x, -way.y)) + kAside;
  }
  elevation_degrees = std::clamp(Degrees(std::atan2(way.z, level)), kAside - 90, 90 - kAside);
}

void Camera::LookStraightAt(const Vec3d& facing, const Vec3d& right) {
  const Vec3d way = Normalized(facing);
  constexpr double kAlmostLevel = 0.9999;
  azimuth_degrees = std::abs(way.z) < kAlmostLevel ? Degrees(std::atan2(way.x, -way.y))
                                                   : Degrees(std::atan2(right.y, right.x));
  elevation_degrees = Degrees(std::asin(std::clamp(way.z, -1.0, 1.0)));
}

void Camera::FitTo(const Bounds& bounds, double aspect_ratio) {
  target = bounds.center();
  const double radius = std::max(Length(bounds.size()) / 2, 0.01);
  const double half_vertical = Radians(vertical_field_degrees) / 2;
  const double half_horizontal = std::atan(std::tan(half_vertical) * aspect_ratio);
  distance_mm = radius / std::sin(std::min(half_vertical, half_horizontal));
}

}  // namespace mulciber
