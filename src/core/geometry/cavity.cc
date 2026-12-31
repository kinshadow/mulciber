#include "core/geometry/cavity.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <limits>
#include <numeric>
#include <optional>
#include <utility>
#include <vector>

#include "core/geometry/boolean.h"
#include "core/geometry/level_surface.h"
#include "core/geometry/parallel.h"
#include "core/geometry/surface_finder.h"
#include "core/geometry/surface_rays.h"

namespace mulciber {
namespace {

struct Canceled : std::exception {};

double AreaOf(const SurfaceFinder& surface) {
  return std::transform_reduce(
      surface.facets().begin(), surface.facets().end(), 0.0, std::plus<>(),
      [](const Facet& f) { return Length(Cross(f[1] - f[0], f[2] - f[0])) / 2; });
}

// Takes away shells that are outside of the solid, which may have borders, and cavities that are
// too small to be of use.
void KeepInside(const SurfaceFinder& solid, double wall, const Vec3d& origin,
                const std::function<void(double)>& report, LevelSurface& surface) {
  auto& [places, triangles] = surface;
  std::vector<std::uint32_t> shells(places.size());
  std::iota(shells.begin(), shells.end(), 0U);
  const auto shell_of = [&](std::uint32_t vertex) {
    while (shells[vertex] != vertex) {
      shells[vertex] = shells[shells[vertex]];
      vertex = shells[vertex];
    }
    return vertex;
  };
  for (const Triangle& t : triangles) {
    for (const std::size_t i : {1U, 2U}) {
      const std::uint32_t a = shell_of(t[0]);
      const std::uint32_t b = shell_of(t[i]);
      shells[std::max(a, b)] = std::min(a, b);
    }
  }
  std::vector<double> volumes(places.size());
  for (const Triangle& t : triangles) {
    volumes[shell_of(t[0])] +=
        Dot(places[t[0]] - origin, Cross(places[t[1]] - origin, places[t[2]] - origin)) / 6;
  }
  std::vector<std::uint8_t> is_kept(places.size());
  ForEachInParallel(
      places.size(),
      [&](std::size_t i) {
        const bool is_shell = shells[i] == i;
        // A negative one is around an island.
        const bool is_tiny = volumes[i] >= 0 && volumes[i] < wall * wall * wall;
        is_kept[i] = is_shell && !is_tiny && IsInside(solid, places[i]) ? 1 : 0;
      },
      report);
  std::erase_if(triangles, [&](const Triangle& t) { return is_kept[shell_of(t[0])] == 0; });
  constexpr std::uint32_t kGone = std::numeric_limits<std::uint32_t>::max();
  std::vector<std::uint32_t> numbers(places.size(), kGone);
  std::uint32_t next = 0;
  for (std::uint32_t i = 0; i < places.size(); ++i) {
    if (is_kept[shell_of(i)] != 0) {
      places[next] = places[i];
      numbers[i] = next++;
    }
  }
  places.resize(next);
  for (Triangle& t : triangles) {
    t = {numbers[t[0]], numbers[t[1]], numbers[t[2]]};
  }
}

}  // namespace

std::variant<Cavity, CavityError> MakeCavity(const Mesh& solid, double wall_mm,
                                             SolidProgress& progress) {
  try {
    const std::optional<double> volume = SolidVolume(solid);
    if (!volume || *volume <= 0) {
      return CavityError::kNotSolid;
    }
    const SurfaceFinder surface(solid);
    // Finer is slower, and coarser is less exact. Large surfaces would need too many triangles.
    constexpr double kStepsInWall = 2.5;
    constexpr double kMostStepsAcross = 700;
    const double step =
        std::max(wall_mm / kStepsInWall, std::sqrt(AreaOf(surface)) / kMostStepsAcross);
    // Shows progress in a part of this work, and ends it if it was canceled.
    const auto report = [&progress](double from, double to) {
      return [&progress, from, to](double part) {
        progress.SetFraction(from + (to - from) * part);
        if (progress.is_canceled()) {
          throw Canceled();
        }
      };
    };
    LevelSurface level = MakeLevelSurface(
        surface, solid.bounds(),
        {.distance_mm = wall_mm,
         .step_mm = step,
         .is_wanted = [&surface](const Vec3d& place) { return IsInside(surface, place); },
         .report = report(0, 0.65)});
    KeepInside(surface, wall_mm, solid.bounds().minimum, report(0.65, 0.7), level);
    if (level.triangles.empty()) {
      return CavityError::kNoRoom;
    }
    const std::vector<Vec3f> vertices =
        MovedToLevel(surface, level.places, wall_mm, step, report(0.7, 0.8));
    // The best that flat triangles can do where the inside bends around an inner corner.
    const double bend = step * step / (8 * wall_mm);
    const double error = std::max(0.01 * wall_mm, bend);
    progress.SetFraction(0.8);
    MeshPtr mesh = SimplifiedClosed(vertices, level.triangles, error);
    progress.SetFraction(0.95);
    std::optional<double> space = mesh ? SolidVolume(*mesh) : std::nullopt;
    if (!space || *space <= 0) {
      auto whole = Mesh::Create(vertices, level.triangles);
      mesh = std::holds_alternative<MeshPtr>(whole) ? std::get<MeshPtr>(std::move(whole)) : nullptr;
      space = mesh ? SolidVolume(*mesh) : std::nullopt;
    }
    if (progress.is_canceled()) {
      return CavityError::kCanceled;
    }
    if (!space || *space <= 0) {
      return CavityError::kFailed;
    }
    return Cavity{std::move(mesh), *space, *volume, error + bend};
  } catch (const Canceled&) {
    return CavityError::kCanceled;
  } catch (const std::exception&) {
    return CavityError::kFailed;
  }
}

}  // namespace mulciber
