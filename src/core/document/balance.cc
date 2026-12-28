#include "core/document/balance.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <span>
#include <utility>

#include "core/document/printed_surface.h"

namespace mulciber {
namespace {

// What is no higher than this above the ground touches it.
constexpr double kTouchingMm = 0.05;

// Of a closed surface. Nothing if it isn't closed.
std::optional<Vec3d> CenterOfMass(std::span<const Facet> facets) {
  if (facets.empty()) {
    return std::nullopt;
  }
  const Vec3d start = facets.front()[0];
  double volume = 0;
  double area = 0;
  Vec3d sum;
  Vec3d open;  // The sum of all areas with their directions is 0 for a closed surface.
  for (const Facet& facet : facets) {
    const Vec3d a = facet[0] - start;
    const Vec3d b = facet[1] - start;
    const Vec3d c = facet[2] - start;
    const Vec3d normal = Cross(b - a, c - a);
    const double part = Dot(a, Cross(b, c));
    volume += part;
    sum = sum + (a + b + c) * part;
    area += Length(normal);
    open = open + normal;
  }
  constexpr double kClosed = 1e-4;
  if (!(volume > 0) || Length(open) > kClosed * area) {
    return std::nullopt;
  }
  return start + sum * (1 / (4 * volume));
}

double Turn(const Vec3d& a, const Vec3d& b, const Vec3d& c) {
  return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

// The corners around points, seen from above, counterclockwise.
std::vector<Vec3d> Around(std::vector<Vec3d> points) {
  std::ranges::sort(
      points, [](const Vec3d& a, const Vec3d& b) { return a.x != b.x ? a.x < b.x : a.y < b.y; });
  const auto same = std::ranges::unique(
      points, [](const Vec3d& a, const Vec3d& b) { return a.x == b.x && a.y == b.y; });
  points.erase(same.begin(), same.end());
  if (points.size() < 3) {
    return points;
  }
  std::vector<Vec3d> result;
  const auto add_side = [&result](const auto& side) {
    const std::size_t before = result.size();
    for (const Vec3d& point : side) {
      while (result.size() >= before + 2 &&
             Turn(result[result.size() - 2], result.back(), point) <= 0) {
        result.pop_back();
      }
      result.push_back(point);
    }
    result.pop_back();  // The other side begins with it.
  };
  add_side(points);
  std::ranges::reverse(points);
  add_side(points);
  return result;
}

// Where the surface is within reach of the ground.
std::vector<Vec3d> Touching(std::span<const Facet> facets, double ground_mm) {
  const double level = ground_mm + kTouchingMm;
  std::vector<Vec3d> result;
  for (const Facet& facet : facets) {
    for (std::size_t i = 0; i < 3; ++i) {
      const Vec3d& from = facet.at(i);
      const Vec3d& to = facet.at((i + 1) % 3);
      if (from.z <= level) {
        result.push_back({from.x, from.y, ground_mm});
      }
      if ((from.z <= level) != (to.z <= level)) {
        const Vec3d there = from + (to - from) * ((level - from.z) / (to.z - from.z));
        result.push_back({there.x, there.y, ground_mm});
      }
    }
  }
  return result;
}

}  // namespace

std::optional<Balance> FindBalance(const Object& object, const Matrix4& world, double ground_mm,
                                   SolidProgress& progress) {
  const auto solid = FindPrintedSolid(object, world, progress);
  if (!solid || !solid->is_solid) {
    return std::nullopt;
  }
  const std::vector<Facet>& facets = solid->facets;
  const auto center = CenterOfMass(facets);
  if (!center) {
    return std::nullopt;
  }
  Balance result{.center = *center};
  double lowest = std::numeric_limits<double>::infinity();
  for (const Facet& facet : facets) {
    lowest = std::min({lowest, facet[0].z, facet[1].z, facet[2].z});
  }
  result.is_on_ground = std::abs(lowest - ground_mm) <= kTouchingMm;
  if (!result.is_on_ground) {
    return result;
  }
  result.base = Around(Touching(facets, ground_mm));
  if (result.base.size() < 3) {
    return result;
  }
  double inside = std::numeric_limits<double>::infinity();
  for (std::size_t i = 0; i < result.base.size(); ++i) {
    const Vec3d& from = result.base[i];
    const Vec3d& to = result.base[(i + 1) % result.base.size()];
    inside = std::min(inside, Turn(from, to, *center) / std::hypot(to.x - from.x, to.y - from.y));
  }
  result.lean_degrees = std::max(
      0.0, std::atan2(inside, std::max(center->z - ground_mm, 0.0)) * 180 / std::numbers::pi);
  return result;
}

}  // namespace mulciber
