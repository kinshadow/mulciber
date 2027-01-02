#include "core/document/thin_walls.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <utility>

#include "core/document/printed_surface.h"
#include "core/geometry/parallel.h"
#include "core/geometry/surface_finder.h"
#include "core/geometry/surface_rays.h"

namespace mulciber {
namespace {

// Two surfaces make a wall if they are turned to each other by less than about 37 degrees.
constexpr double kLeastCosine = 0.8;
// So that a wall of exactly the limit isn't thinner than it, in spite of rounding, and of the flat
// sides that stand for a round one.
constexpr double kAllowance = 0.99;
constexpr double kNotThin = std::numeric_limits<double>::infinity();

struct Canceled {};

class WallFinder {
 public:
  WallFinder(const SurfaceFinder& finder, double limit_mm, double size_mm)
      : finder_(&finder),
        limit_(limit_mm * kAllowance),
        coarse_(std::max(limit_mm * 2, size_mm / 150)),
        fine_(std::max(limit_mm / 2, size_mm / 1500)) {}

  // Returns whether all of it is thin. If only a part is, that is added to `found`.
  bool Look(const Facet& facet, const Vec3d& inward, ThinWalls& found) const {
    const std::array<double, 3> sides = {Length(facet[1] - facet[0]), Length(facet[2] - facet[1]),
                                         Length(facet[0] - facet[2])};
    const auto longest =
        static_cast<std::size_t>(std::distance(sides.begin(), std::ranges::max_element(sides)));
    const double size = sides.at(longest);
    if (size <= coarse_) {
      const Vec3d middle = (facet[0] + facet[1] + facet[2]) * (1.0 / 3);
      const bool is_thin = IsThin(middle, inward, found);
      if (size <= fine_ || std::ranges::all_of(facet, [&](const Vec3d& corner) {
            constexpr double kAside = 0.02;  // The corner itself belongs to others too.
            return IsThin(corner + ((middle - corner) * kAside), inward, found) == is_thin;
          })) {
        return is_thin;
      }
    }
    const Vec3d& from = facet.at(longest);
    const Vec3d& to = facet.at((longest + 1) % 3);
    const Vec3d& across = facet.at((longest + 2) % 3);
    const Vec3d half = (from + to) * 0.5;
    const Facet first = {from, half, across};
    const Facet second = {half, to, across};
    const bool first_is_thin = Look(first, inward, found);
    const bool second_is_thin = Look(second, inward, found);
    if (first_is_thin != second_is_thin) {
      Add(first_is_thin ? first : second, found);
    }
    return first_is_thin && second_is_thin;
  }

  static void Add(const Facet& facet, ThinWalls& found) {
    found.places.push_back(facet);
    found.area_mm2 += Length(Cross(facet[1] - facet[0], facet[2] - facet[0])) / 2;
  }

 private:
  bool IsThin(const Vec3d& p, const Vec3d& inward, ThinWalls& found) const {
    const auto out = WayOutOf(*finder_, p, inward, limit_);
    if (!out || out->cosine < kLeastCosine) {
      return false;
    }
    found.thinnest_mm = std::min(found.thinnest_mm, out->distance);
    return true;
  }

  const SurfaceFinder* finder_;
  double limit_;
  double coarse_;  // Nothing thin that is smaller than this is looked for in a large triangle.
  double fine_;    // How exactly the border is followed.
};

}  // namespace

std::optional<ThinWalls> FindThinWalls(const Object& object, const Matrix4& to_place,
                                       double limit_mm, SolidProgress& progress) {
  const auto solid = FindPrintedSolid(object, to_place, progress);
  if (!solid) {
    return std::nullopt;
  }
  ThinWalls result;
  result.thinnest_mm = kNotThin;
  const std::vector<Facet>& facets = solid->facets;
  if (facets.empty() || !(limit_mm > 0)) {
    result.thinnest_mm = 0;
    return result;
  }
  std::vector<Vec3f> vertices;
  std::vector<Triangle> triangles;
  vertices.reserve(facets.size() * 3);
  triangles.reserve(facets.size());
  Bounds bounds{facets.front()[0], facets.front()[0]};
  for (const Facet& facet : facets) {
    const auto first = static_cast<std::uint32_t>(vertices.size());
    for (const Vec3d& corner : facet) {
      vertices.push_back({static_cast<float>(corner.x), static_cast<float>(corner.y),
                          static_cast<float>(corner.z)});
      bounds = bounds.MergedWith({corner, corner});
    }
    triangles.push_back({first, first + 1, first + 2});
  }
  const SurfaceFinder finder(vertices, triangles);
  const WallFinder walls(finder, limit_mm, Length(bounds.size()));
  std::mutex mutex;
  try {
    ForEachInParallel(
        facets.size(),
        [&](std::size_t i) {
          const Facet& facet = finder.facets()[i];
          const Vec3d normal = Cross(facet[1] - facet[0], facet[2] - facet[0]);
          if (!(Length(normal) > 0) || progress.is_canceled()) {
            return;
          }
          ThinWalls found;
          found.thinnest_mm = kNotThin;
          if (walls.Look(facet, Normalized(normal) * -1, found)) {
            WallFinder::Add(facet, found);
          }
          if (!found.places.empty()) {
            const std::lock_guard lock(mutex);
            result.places.insert(result.places.end(), found.places.begin(), found.places.end());
            result.area_mm2 += found.area_mm2;
            result.thinnest_mm = std::min(result.thinnest_mm, found.thinnest_mm);
          }
        },
        [&progress](double /*done*/) {
          if (progress.is_canceled()) {
            throw Canceled();
          }
        });
  } catch (const Canceled&) {
    return std::nullopt;
  }
  if (progress.is_canceled()) {
    return std::nullopt;
  }
  if (result.places.empty()) {
    result.thinnest_mm = 0;
  }
  return result;
}

}  // namespace mulciber
