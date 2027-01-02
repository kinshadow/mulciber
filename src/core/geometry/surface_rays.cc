#include "core/geometry/surface_rays.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <vector>

#include "core/geometry/box_tree.h"

namespace mulciber {
namespace {

constexpr double kNoLimit = std::numeric_limits<double>::infinity();

double At(const Vec3d& v, std::size_t axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

bool Meets(const Box& box, const Vec3d& p, const Vec3d& direction, double limit) {
  if (box.minimum[0] > box.maximum[0]) {
    return false;  // Empty. The numbers below would say that it is everywhere.
  }
  double from = 0;
  double to = limit;
  for (std::size_t i = 0; i < 3; ++i) {
    const double a = (box.minimum[i] - At(p, i)) / At(direction, i);
    const double b = (box.maximum[i] - At(p, i)) / At(direction, i);
    from = std::max(from, std::min(a, b));
    to = std::min(to, std::max(a, b));
  }
  constexpr double kRounding = 1e-6;
  return from <= to + kRounding;
}

// Calls `visit` with the distance and the slope of each triangle that a ray goes through. The slope
// is the cosine to the normal, so it is positive if the ray comes out of the back. At an edge,
// `visit` is told that it isn't sure, and says whether to go on. False if not.
template <typename Visit>
bool FollowRay(const SurfaceFinder& finder, const Vec3d& p, const Vec3d& direction, double limit,
               const Visit& visit) {
  constexpr double kNearEdge = 1e-9;
  const BoxTree& tree = finder.tree();
  std::vector<std::size_t> waiting = {1};
  while (!waiting.empty()) {
    const std::size_t node = waiting.back();
    waiting.pop_back();
    if (!Meets(tree.node(node), p, direction, limit)) {
      continue;
    }
    if (!tree.IsLeaf(node)) {
      waiting.push_back(2 * node);
      waiting.push_back(2 * node + 1);
      continue;
    }
    for (const BoxTree::Item& item : tree.Items(node)) {
      const auto& [a, b, c] = finder.facets()[item.number];
      const Vec3d normal = Cross(b - a, c - a);
      const double size = Length(normal);
      const double slope = Dot(normal, direction);
      if (size == 0) {
        continue;
      }
      // Parts of the triangle on each side of where the ray passes.
      const double u = Dot(Cross(b - p, c - p), direction) / size;
      const double v = Dot(Cross(c - p, a - p), direction) / size;
      const double w = Dot(Cross(a - p, b - p), direction) / size;
      if (std::max({u, v, w}) > kNearEdge && std::min({u, v, w}) < -kNearEdge) {
        continue;  // Beside it.
      }
      const bool is_sure = std::min({std::abs(u), std::abs(v), std::abs(w)}) > kNearEdge;
      if (const double distance = Dot(a - p, normal) / slope; !is_sure || distance > 0) {
        if (!visit(distance, slope / size, is_sure)) {
          return false;
        }
      }
    }
  }
  return true;
}

}  // namespace

bool IsInside(const SurfaceFinder& finder, const Vec3d& p) {
  // Slanted, so that it rarely meets an edge. If it does, another one is tried.
  Vec3d direction = Normalized({0.5377, 0.1833, 0.8231});
  constexpr int kTries = 8;
  for (int i = 0; i < kTries; ++i) {
    int turns = 0;
    if (FollowRay(finder, p, direction, kNoLimit,
                  [&turns](double /*distance*/, double slope, bool is_sure) {
                    turns += slope > 0 ? 1 : -1;
                    return is_sure;
                  })) {
      return turns > 0;
    }
    direction = Normalized({direction.y + 0.137, -direction.z, direction.x - 0.071});
  }
  return false;
}

std::optional<WayOut> WayOutOf(const SurfaceFinder& finder, const Vec3d& p, const Vec3d& direction,
                               double limit) {
  WayOut result{.distance = limit};
  FollowRay(finder, p, direction, limit,
            [&result](double distance, double slope, bool /*is_sure*/) {
              // Not a number if the ray lies in the triangle.
              if (slope > 0 && distance > 0 && distance < result.distance) {
                result = {distance, slope};
              }
              return true;
            });
  return result.cosine > 0 ? std::optional(result) : std::nullopt;
}

double DistanceOut(const SurfaceFinder& finder, const Vec3d& p, const Vec3d& direction,
                   double limit) {
  const auto out = WayOutOf(finder, p, direction, limit);
  return out ? out->distance : limit;
}

}  // namespace mulciber
