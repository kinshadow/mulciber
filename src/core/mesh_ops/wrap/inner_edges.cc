#include "core/mesh_ops/wrap/inner_edges.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <map>
#include <optional>

#include "core/geometry/parallel.h"
#include "core/geometry/sides.h"

namespace mulciber {
namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();
// The cosine of 20°. Flatter edges look right without this.
constexpr double kSameSide = 0.94;

bool AreOnOneSide(const Footing& a, const Footing& b) {
  return Dot(a.normal, b.normal) > kSameSide;
}

// The place that is nearest to three planes. Where these don't settle it, as along an edge, it is
// the one nearest to `start`.
Vec3d WherePlanesMeet(const std::array<const Footing*, 3>& planes, const Vec3d& start) {
  constexpr double kPull = 0.01;
  Vec3d x{kPull, 0, 0};
  Vec3d y{0, kPull, 0};
  Vec3d z{0, 0, kPull};
  Vec3d sum;
  for (const Footing* plane : planes) {
    const Vec3d& n = plane->normal;
    x = x + n * n.x;
    y = y + n * n.y;
    z = z + n * n.z;
    sum = sum + n * Dot(n, plane->place - start);
  }
  // It is symmetric, so rows and columns are the same.
  const double size = Dot(x, Cross(y, z));
  return start +
         Vec3d{Dot(sum, Cross(y, z)), Dot(sum, Cross(z, x)), Dot(sum, Cross(x, y))} * (1 / size);
}

std::optional<Vec3d> InnerEdgeAt(const std::array<const Footing*, 3>& corners,
                                 const SurfaceFinder& surface, double step) {
  bool goes_inward = false;
  for (std::size_t i = 0; i < 3; ++i) {
    const Footing& a = *corners.at(i);
    const Footing& b = *corners.at((i + 1) % 3);
    if (!a.is_known || !b.is_known) {
      return std::nullopt;
    }
    if (AreOnOneSide(a, b)) {
      continue;
    }
    // On an edge that goes outward, the normals lean away from each other. Where one of these ends
    // at an edge that goes inward, there is a corner to reach as well.
    goes_inward = goes_inward || Dot(b.place - a.place, b.normal - a.normal) < 0;
  }
  if (!goes_inward) {
    return std::nullopt;
  }
  const Vec3d middle = (corners[0]->place + corners[1]->place + corners[2]->place) * (1.0 / 3);
  const Vec3d result = WherePlanesMeet(corners, middle);
  // Narrow corners are deeper, but a skin that goes in there would cross itself.
  constexpr double kDeepest = 3;
  constexpr double kNearEnough = 0.1;
  if (Length(result - middle) > kDeepest * step ||
      !(surface.NearestTo(result, kNearEnough * step).distance < kNearEnough * step)) {
    return std::nullopt;
  }
  return result;
}

}  // namespace

std::vector<Vec3f> ReachIntoEdges(std::vector<Vec3f>& vertices, std::vector<Triangle>& triangles,
                                  const std::vector<Footing>& footings,
                                  const SurfaceFinder& surface, double step,
                                  OperationContext& context) {
  const std::size_t old_count = triangles.size();
  const std::size_t first_added = vertices.size();
  std::vector<std::optional<Vec3d>> found(old_count);
  ForEachInParallel(
      old_count,
      [&](std::size_t i) {
        const Triangle& t = triangles[i];
        found[i] = InnerEdgeAt({&footings[t[0]], &footings[t[1]], &footings[t[2]]}, surface, step);
      },
      [&context](double /*part*/) { context.Check(); });
  std::vector<std::uint32_t> added(old_count, kNone);
  std::vector<Vec3f> bevel;
  for (std::size_t i = 0; i < old_count; ++i) {
    if (found[i]) {
      added[i] = static_cast<std::uint32_t>(vertices.size());
      vertices.push_back(ToFloat(*found[i]));
      const Triangle& t = triangles[i];
      bevel.push_back(
          ToFloat((ToDouble(vertices[t[0]]) + ToDouble(vertices[t[1]]) + ToDouble(vertices[t[2]])) *
                  (1.0 / 3)));
    }
  }
  if (bevel.empty()) {
    return bevel;
  }
  const auto across = SideTable(triangles, first_added, context.memory()).Across(context.memory());
  std::vector<Triangle> result;
  result.reserve(old_count + 2 * (vertices.size() - first_added));
  // Two triangles can share two edges. Only one of them can be turned. This has the first one.
  std::map<std::array<std::uint32_t, 2>, Side> turned;
  for (std::size_t i = 0; i < old_count; ++i) {
    const Triangle t = triangles[i];
    if (added[i] == kNone) {
      result.push_back(t);
      continue;
    }
    for (std::size_t k = 0; k < 3; ++k) {
      const std::uint32_t a = t.at(k);
      const std::uint32_t b = t.at((k + 1) % 3);
      const Side side = static_cast<Side>(3 * i + k);
      const Side other = across[side];
      const std::uint32_t beside = other < kManySides ? added[other / 3] : kNone;
      if (beside != kNone && !AreOnOneSide(footings[a], footings[b])) {
        const Side edge = std::min(side, other);
        const auto [turn, is_new] =
            turned.try_emplace({std::min(added[i], beside), std::max(added[i], beside)}, edge);
        if (turn->second == edge) {
          // The triangle on the other side does the other half.
          result.push_back({a, beside, added[i]});
          continue;
        }
      }
      result.push_back({a, b, added[i]});
    }
  }
  triangles = std::move(result);
  return bevel;
}

}  // namespace mulciber
