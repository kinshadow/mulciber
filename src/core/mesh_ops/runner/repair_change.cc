#include "core/mesh_ops/runner/repair_change.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "core/geometry/parallel.h"
#include "core/geometry/surface_finder.h"
#include "core/geometry/surface_rays.h"

namespace mulciber {
namespace {

struct Stopped {};

struct Farthest {
  double distance = 0;
  std::array<Vec3d, 2> place = {};
};

// How far each of some triangles is from a surface, at places that are at most `step` apart unless
// the triangle is huge. If the surface is a solid, places inside of it can be left out.
std::vector<Farthest> DistancesTo(const SurfaceFinder& surface, const Mesh& mesh,
                                  const std::vector<std::uint32_t>& triangles, double step,
                                  bool only_outside, const std::function<bool()>& should_stop) {
  std::vector<Farthest> result(triangles.size());
  ForEachInParallel(
      triangles.size(),
      [&](std::size_t i) {
        const Triangle& t = mesh.triangles()[triangles[i]];
        const Vec3d a = ToDouble(mesh.vertices()[t[0]]);
        const Vec3d b = ToDouble(mesh.vertices()[t[1]]) - a;
        const Vec3d c = ToDouble(mesh.vertices()[t[2]]) - a;
        const double longest = std::max({Length(b), Length(c), Length(c - b)});
        constexpr double kMostParts = 32;
        // At least two, so that the middles of its sides count.
        const int parts = static_cast<int>(std::clamp(std::ceil(longest / step), 2.0, kMostParts));
        for (int j = 0; j <= parts; ++j) {
          for (int k = 0; j + k <= parts; ++k) {
            const Vec3d place =
                a + b * (static_cast<double>(j) / parts) + c * (static_cast<double>(k) / parts);
            const NearestPlace nearest = surface.NearestTo(place);
            if (nearest.distance > result[i].distance &&
                !(only_outside && IsInside(surface, place))) {
              result[i] = {nearest.distance, {place, nearest.point}};
            }
          }
        }
      },
      [&should_stop](double /*part*/) {
        if (should_stop && should_stop()) {
          throw Stopped();
        }
      });
  return result;
}

}  // namespace

std::optional<RepairChange> MeasureChange(const Mesh& before, const RepairOutcome& outcome,
                                          const std::function<bool()>& should_stop) {
  RepairChange result{.largest_mm = outcome.largest_move_mm, .place = {}, .gone = {}};
  if (outcome.sources.empty()) {
    return result;
  }
  // Most triangles are the same as before, so only the others are looked at.
  std::vector<std::uint8_t> is_there(before.triangles().size());
  std::vector<std::uint32_t> changed;
  for (std::uint32_t i = 0; i < outcome.sources.size(); ++i) {
    const TriangleSource& source = outcome.sources[i];
    if (source.triangle == TriangleSource::kNew || source.is_changed) {
      changed.push_back(i);
    } else {
      is_there[source.triangle] = 1;
    }
  }
  std::vector<std::uint32_t> missing;
  for (std::uint32_t i = 0; i < is_there.size(); ++i) {
    if (is_there[i] == 0) {
      missing.push_back(i);
    }
  }
  const double size = Length(before.bounds().maximum - before.bounds().minimum);
  if (!(size > 0)) {
    return result;
  }
  constexpr double kSteps = 200;
  // Less than this can't be seen, and would only flicker.
  constexpr double kSeen = 5e-4;
  const auto add = [&result](const Farthest& farthest) {
    if (farthest.distance > result.largest_mm) {
      result.largest_mm = farthest.distance;
      result.place = farthest.place;
    }
  };
  try {
    if (!changed.empty()) {
      const SurfaceFinder old(before);
      for (const Farthest& farthest :
           DistancesTo(old, *outcome.mesh, changed, size / kSteps, false, should_stop)) {
        add(farthest);
      }
    }
    if (!missing.empty()) {
      const SurfaceFinder now(*outcome.mesh);
      // Walls that are now inside weren't part of the shape. If something was added around them,
      // the new surface is far from the old one, which was found above.
      const std::vector<Farthest> distances =
          DistancesTo(now, before, missing, size / kSteps, outcome.after.is_solid(), should_stop);
      for (std::size_t i = 0; i < missing.size(); ++i) {
        add(distances[i]);
        if (distances[i].distance > kSeen * size) {
          result.gone.push_back(missing[i]);
        }
      }
    }
  } catch (const Stopped&) {
    return std::nullopt;
  }
  return result;
}

}  // namespace mulciber
