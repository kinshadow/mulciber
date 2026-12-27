#include "core/document/place.h"

#include <array>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace mulciber {
namespace {

Matrix4 FromColumns(const Vec3d& x, const Vec3d& y, const Vec3d& z) {
  const std::array columns = {x, y, z};
  Matrix4 result;
  for (std::size_t i = 0; i < columns.size(); ++i) {
    const Vec3d& column = columns.at(i);
    result.at(0, i) = column.x;
    result.at(1, i) = column.y;
    result.at(2, i) = column.z;
  }
  return result;
}

// Rodrigues' formula. `axis` has length 1.
Matrix4 TurnAround(const Vec3d& axis, double cosine, double sine) {
  const auto turned = [&](const Vec3d& v) {
    return v * cosine + Cross(axis, v) * sine + axis * (Dot(axis, v) * (1 - cosine));
  };
  return FromColumns(turned({1, 0, 0}), turned({0, 1, 0}), turned({0, 0, 1}));
}

Matrix4 TurnAround(const Vec3d& axis, double degrees) {
  // Quarter turns are exact.
  constexpr std::array kCosines = {1.0, 0.0, -1.0, 0.0};
  constexpr std::array kSines = {0.0, 1.0, 0.0, -1.0};
  const double quarters = std::remainder(degrees, 360.0) / 90;
  if (quarters == std::round(quarters)) {
    const auto quarter = static_cast<std::size_t>(static_cast<int>(quarters) + 4) % 4;
    return TurnAround(axis, kCosines.at(quarter), kSines.at(quarter));
  }
  const double radians = degrees * std::numbers::pi / 180;
  return TurnAround(axis, std::cos(radians), std::sin(radians));
}

// Two directions on a face. The first is level, if there is only one such.
void AxesOnFace(const Vec3d& normal, Vec3d& x, Vec3d& y) {
  constexpr double kFlat = 0.999999;
  x = std::abs(normal.z) > kFlat ? Normalized(Vec3d{1, 0, 0} - normal * normal.x)
                                 : Normalized(Cross({0, 0, 1}, normal));
  y = Cross(normal, x);
  if (y.y < 0 && std::abs(normal.z) > kFlat) {
    y = y * -1;  // Also on faces that look down, y goes to the back.
  }
}

}  // namespace

Matrix4 TurnFromTo(const Vec3d& from, const Vec3d& to) {
  const double cosine = Dot(from, to);
  const Vec3d cross = Cross(from, to);
  const double sine = Length(cross);
  constexpr double kNothing = 1e-12;
  if (sine > kNothing) {
    return TurnAround(cross * (1 / sine), cosine, sine);
  }
  if (cosine > 0) {
    return {};
  }
  // Half a turn, which can go around any axis. If possible, what stands goes on standing.
  constexpr double kSteep = 0.7;
  const Vec3d aside = std::abs(from.z) < kSteep ? Vec3d{0, 0, 1} : Vec3d{1, 0, 0};
  return TurnAround(Normalized(aside - from * Dot(aside, from)), -1, 0);
}

bool IsRoundThing(const Feature& feature) { return feature.uses_middle(); }

bool CanPlaceWith(const Feature& moving, const Feature& target) {
  return moving.kind == Feature::Kind::kFace ? target.kind == Feature::Kind::kFace
                                             : IsRoundThing(moving) && IsRoundThing(target);
}

Vec3d MiddleOfFace(const Feature& face) {
  Vec3d sum;
  double total = 0;
  for (const Facet& corners : face.surface) {
    const double area = Length(Cross(corners[1] - corners[0], corners[2] - corners[0]));
    // From the first point, which keeps more digits.
    sum = sum + ((corners[0] + corners[1] + corners[2]) * (1.0 / 3) - face.point) * area;
    total += area;
  }
  return total > 0 ? face.point + sum * (1 / total) : face.point;
}

std::optional<Matrix4> PlacementOf(const Feature& moving, const Feature& target,
                                   const PlaceOptions& options) {
  if (!CanPlaceWith(moving, target)) {
    return std::nullopt;
  }
  const Vec3d& z = target.direction;
  const bool is_round = IsRoundThing(moving);
  // Where `moving` should point.
  double side = is_round && Dot(moving.direction, z) >= 0 ? 1 : -1;
  if (options.is_turned_over) {
    side = -side;
  }
  Vec3d from;
  Vec3d to;
  if (is_round) {
    from = moving.point;
    to = options.lines_up_heights ? target.point
                                  : target.point + z * Dot(moving.point - target.point, z);
  } else if (options.line_up == PlaceOptions::LineUp::kClicked) {
    from = moving.point;
    to = target.point;
  } else {
    from = MiddleOfFace(moving);
    to = options.line_up == PlaceOptions::LineUp::kMiddles ? MiddleOfFace(target)
                                                           : from - z * Dot(from - target.point, z);
  }
  to = to + z * options.gap_mm;
  if (!is_round) {
    Vec3d x;
    Vec3d y;
    AxesOnFace(z, x, y);
    to = to + x * options.shift_x_mm + y * options.shift_y_mm;
  }
  return Matrix4::Translation(to) * TurnAround(z, options.turn_degrees) *
         TurnFromTo(moving.direction, z * side) * Matrix4::Translation(from * -1);
}

}  // namespace mulciber
