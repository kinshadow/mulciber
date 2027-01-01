#ifndef MULCIBER_CORE_GEOMETRY_LEVEL_SURFACE_H_
#define MULCIBER_CORE_GEOMETRY_LEVEL_SURFACE_H_

#include <cstdint>
#include <functional>
#include <span>
#include <vector>

#include "core/geometry/mesh.h"
#include "core/geometry/surface_finder.h"

namespace mulciber {

// Everything that is at one distance from another surface, on both sides of it, as closed shells.
// They face the old surface. What is farther away is behind them.
struct LevelSurface {
  std::vector<Vec3d> places;
  std::vector<Triangle> triangles;
};

struct LevelOptions {
  double distance_mm = 1;
  double step_mm = 0.5;  // Of the grid that is used. Smaller finds more detail.
  // How far to look around the bounds of the old surface. At 0, shells can be open there.
  double margin_mm = 0;
  // Whether a place can matter. Only for speed, and asked for places that are not near the old
  // surface. Everything matters if this is empty.
  std::function<bool(const Vec3d&)> is_wanted = {};
  // Called now and then with the part that is done, from 0 to 1. May throw to end the work.
  std::function<void(double)> report;
};

// Works on all processor cores.
[[nodiscard]] LevelSurface MakeLevelSurface(const SurfaceFinder& surface, const Bounds& bounds,
                                            const LevelOptions& options);

// Distances between points of the grid are estimated. This makes those of the vertices right.
[[nodiscard]] std::vector<Vec3f> MovedToLevel(const SurfaceFinder& surface,
                                              std::span<const Vec3d> places, double distance_mm,
                                              double step_mm,
                                              const std::function<void(double)>& report);

// A closed surface with fewer triangles, each of which is at most about `error_mm` away. Null if
// nothing is left. Vertices for which `is_locked` isn't 0 stay. It can be empty. `check` is called
// now and then, and may throw to end the work. With `may_be_open`, the edge of an open surface
// stays as it is.
[[nodiscard]] MeshPtr SimplifiedClosed(std::vector<Vec3f> old_vertices,
                                       std::span<const Triangle> old_triangles, double error_mm,
                                       std::vector<std::uint8_t> is_locked = {},
                                       const std::function<void()>& check = {},
                                       bool may_be_open = false);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_LEVEL_SURFACE_H_
