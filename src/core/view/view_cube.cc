#include "core/view/view_cube.h"

#include <cmath>
#include <cstddef>
#include <numbers>

namespace mulciber {
namespace {

// Edges and corners go this far onto a face from where they are.
constexpr double kEdgeWidth = 0.45;

constexpr double kDegrees = 180 / std::numbers::pi;

constexpr std::array kFaces = {CubeSpot{0, -1, 0}, CubeSpot{0, 1, 0}, CubeSpot{1, 0, 0},
                               CubeSpot{-1, 0, 0}, CubeSpot{0, 0, 1}, CubeSpot{0, 0, -1}};

Vec3d ToVector(const CubeSpot& spot) {
  return {static_cast<double>(spot.x), static_cast<double>(spot.y), static_cast<double>(spot.z)};
}

// The directions of the view in the world.
struct Axes {
  Vec3d right;
  Vec3d up;
  Vec3d back;  // Toward the camera.
};

Axes AxesOf(const Camera& camera) {
  const double azimuth = camera.azimuth_degrees / kDegrees;
  const double elevation = camera.elevation_degrees / kDegrees;
  const Vec3d right{std::cos(azimuth), std::sin(azimuth), 0};
  const Vec3d back{std::sin(azimuth) * std::cos(elevation),
                   -std::cos(azimuth) * std::cos(elevation), std::sin(elevation)};
  return {right, Cross(back, right), back};
}

ViewPoint Seen(const Axes& axes, const Vec3d& point) {
  return {Dot(axes.right, point), -Dot(axes.up, point)};
}

// Which way the text on a face goes up.
Vec3d UpOf(const CubeSpot& face) {
  return face.z == 0 ? Vec3d{0, 0, 1} : Vec3d{0, static_cast<double>(face.z), 0};
}

// Seen exactly from the side, a face has no area.
bool IsSeen(const Axes& axes, const CubeSpot& face) {
  constexpr double kSmallest = 1e-3;
  return Dot(axes.back, ToVector(face)) > kSmallest;
}

struct Range {
  double from;
  double to;
};

// The part of a face along one of its directions, where the spot has `sign`.
Range RangeOf(double sign) {
  if (sign == 0) {
    return {-1 + kEdgeWidth, 1 - kEdgeWidth};
  }
  return sign > 0 ? Range{1 - kEdgeWidth, 1} : Range{-1, -1 + kEdgeWidth};
}

CubeArea AreaOf(const Axes& axes, const CubeSpot& face, const Range& across, const Range& along) {
  const Vec3d normal = ToVector(face);
  const Vec3d up = UpOf(face);
  const Vec3d right = Cross(up, normal);
  const auto corner = [&](double u, double v) { return Seen(axes, normal + right * u + up * v); };
  return {face,
          {corner(across.from, along.to), corner(across.to, along.to),
           corner(across.to, along.from), corner(across.from, along.from)}};
}

int SignAt(double coordinate) {
  if (std::abs(coordinate) <= 1 - kEdgeWidth) {
    return 0;
  }
  return coordinate > 0 ? 1 : -1;
}

}  // namespace

std::vector<CubeArea> CubeFaces(const Camera& camera) {
  const Axes axes = AxesOf(camera);
  std::vector<CubeArea> result;
  for (const CubeSpot& face : kFaces) {
    if (IsSeen(axes, face)) {
      result.push_back(AreaOf(axes, face, {-1, 1}, {-1, 1}));
    }
  }
  return result;
}

std::optional<CubeSpot> CubeSpotAt(const Camera& camera, const ViewPoint& place) {
  const Axes axes = AxesOf(camera);
  const Vec3d start = axes.right * place.x - axes.up * place.y;
  for (const CubeSpot& face : kFaces) {
    if (!IsSeen(axes, face)) {
      continue;
    }
    // Where the line of sight meets the plane of the face.
    const Vec3d normal = ToVector(face);
    const Vec3d hit = start + axes.back * ((1 - Dot(start, normal)) / Dot(axes.back, normal));
    constexpr double kEnd = 1 + 1e-9;
    if (std::abs(hit.x) <= kEnd && std::abs(hit.y) <= kEnd && std::abs(hit.z) <= kEnd) {
      return CubeSpot{SignAt(hit.x), SignAt(hit.y), SignAt(hit.z)};
    }
  }
  return std::nullopt;
}

std::vector<CubeArea> CubeAreasOf(const Camera& camera, const CubeSpot& spot) {
  const Axes axes = AxesOf(camera);
  const Vec3d direction = ToVector(spot);
  std::vector<CubeArea> result;
  for (const CubeSpot& face : kFaces) {
    const Vec3d normal = ToVector(face);
    if (IsSeen(axes, face) && Dot(direction, normal) > 0) {
      const Vec3d up = UpOf(face);
      result.push_back(AreaOf(axes, face, RangeOf(Dot(direction, Cross(up, normal))),
                              RangeOf(Dot(direction, up))));
    }
  }
  return result;
}

void TurnTo(Camera& camera, const CubeSpot& spot, const Vec3d& pivot) {
  const Vec3d direction = ToVector(spot);
  double azimuth = 0;
  if (spot.x != 0 || spot.y != 0) {
    azimuth = std::atan2(direction.x, -direction.y) * kDegrees;
  } else {
    // From above and below, any side can be at the bottom. The nearest one needs the least turning.
    azimuth = std::round(camera.azimuth_degrees / 90) * 90;
  }
  const double elevation = std::atan2(direction.z, std::hypot(direction.x, direction.y)) * kDegrees;
  camera.Orbit(azimuth - camera.azimuth_degrees, elevation - camera.elevation_degrees, pivot);
}

}  // namespace mulciber
