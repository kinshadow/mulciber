#include "core/view/tilted_plane.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numbers>

#include "core/document/arrange.h"

namespace mulciber {

Matrix4 TiltedPlane::Frame() const {
  return Matrix4::Translation(point) * RotationAround(Axis::kY, lean_right, {}) *
         RotationAround(Axis::kX, -lean_back, {});
}

void TiltedPlane::SetFrame(const Matrix4& frame) {
  point = frame.TransformPoint({});
  SetArrow(frame.TransformVector({0, 0, 1}));
}

void TiltedPlane::SetArrow(const Vec3d& arrow) {
  constexpr double kDegreesPerRadian = 180 / std::numbers::pi;
  const Vec3d unit = Normalized(arrow);
  lean_back = std::asin(std::clamp(unit.y, -1.0, 1.0)) * kDegreesPerRadian;
  // Leaning fully to the back or the front, it doesn't lean to a side.
  lean_right =
      std::hypot(unit.x, unit.z) > 1e-9 ? std::atan2(unit.x, unit.z) * kDegreesPerRadian : 0;
}

std::array<Vec3d, 4> TiltedPlane::OutlineAround(const Bounds& bounds) const {
  const Matrix4 frame = Frame();
  const Vec3d arrow = Arrow();
  const Vec3d center = bounds.center();
  const Vec3d middle = center + arrow * Dot(arrow, point - center);
  // Goes around the box, whatever the angle.
  const double reach = Length(bounds.size()) * 0.55;
  const auto corner = [&](double x, double y) {
    return middle + frame.TransformVector({x * reach, y * reach, 0});
  };
  return {corner(-1, -1), corner(1, -1), corner(1, 1), corner(-1, 1)};
}

}  // namespace mulciber
