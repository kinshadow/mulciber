#include "core/geometry/open_shells.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <tuple>
#include <utility>

#include "core/geometry/shells.h"

namespace mulciber {
namespace {

std::array<Vec3d, 3> PlacesOf(const Mesh& mesh, const Triangle& t, const Vec3d& size) {
  std::array<Vec3d, 3> result;
  for (std::size_t i = 0; i < 3; ++i) {
    const Vec3d p = ToDouble(mesh.vertices()[t.at(i)]);
    result.at(i) = {p.x * size.x, p.y * size.y, p.z * size.z};
  }
  return result;
}

Vec3d NormalOf(const std::array<Vec3d, 3>& places) {
  const Vec3d normal = Cross(places[1] - places[0], places[2] - places[0]);
  const double length = Length(normal);
  return length > 0 ? normal * (1 / length) : Vec3d();
}

// Whether these shells bend to the side that they face, rather than to the one behind them.
bool BendsToFront(const Mesh& mesh, const OpenShells& open, std::span<const Side> across,
                  std::span<const std::uint32_t> places_in_open, const Vec3d& size) {
  constexpr auto kNone = std::numeric_limits<std::uint32_t>::max();
  double bend = 0;
  double roughness = 0;
  double all_bends = 0;
  for (std::size_t i = 0; i < open.triangles.size(); ++i) {
    const auto here = PlacesOf(mesh, open.corners[i], size);
    const Vec3d normal = NormalOf(here);
    for (std::uint32_t k = 0; k < 3; ++k) {
      const Side other = across[open.triangles[i] * 3 + k];
      // Each edge once.
      if (other >= kManySides || other / 3 < open.triangles[i] ||
          places_in_open[other / 3] == kNone) {
        continue;
      }
      const auto beside = PlacesOf(mesh, open.corners[places_in_open[other / 3]], size);
      const Triangle& whole = mesh.triangles()[open.triangles[i]];
      const auto edge = PlacesOf(mesh, {whole.at(k), whole.at((k + 1) % 3), whole.at(k)}, size);
      const Vec3d next = NormalOf(beside);
      const double angle = std::atan2(Length(Cross(normal, next)), Dot(normal, next));
      const Vec3d middle = (beside[0] + beside[1] + beside[2]) * (1.0 / 3);
      const double part = Length(edge[1] - edge[0]) * angle;
      bend += Dot(normal, middle - edge[0]) > 0 ? part : -part;
      roughness += part * part;
      all_bends += part;
    }
  }
  // A rough surface that is flat as a whole bends by about its roughness to either side. Then what
  // is behind it is as good.
  constexpr double kClear = 4;
  // But a few sharp edges that all go the same way say enough.
  constexpr double kMost = 0.5;
  return bend > std::min(kClear * std::sqrt(roughness), kMost * all_bends);
}

// For each shell, whether it has an edge that isn't closed by the shell itself. FindShells also
// calls a shell open where it only touches another one along an edge.
std::vector<std::uint8_t> FindOpen(const Mesh& mesh, const Shells& found,
                                   std::span<const Side> across, MemoryBudget& memory) {
  std::vector<std::uint8_t> result(found.shells.size(), 0);
  struct EdgeSide {
    std::uint32_t shell;
    std::uint32_t low;
    std::uint32_t high;
    int way;  // 1 from the low vertex to the high one, or -1.
  };
  BudgetVector<EdgeSide> sides{BudgetAllocator<EdgeSide>(memory)};
  for (std::uint32_t side = 0; side < across.size(); ++side) {
    const std::uint32_t triangle = side / 3;
    const std::uint32_t shell = found.numbers[triangle];
    // Nor is there anything to do for a shell without area.
    if (found.shells[shell].is_closed || !(found.shells[shell].area_mm2 > 0) ||
        across[side] < kManySides) {
      continue;
    }
    if (across[side] == kNoSide || found.shells[shell].is_one_sided) {
      result[shell] = 1;
      continue;
    }
    const Triangle& t = mesh.triangles()[triangle];
    const std::uint32_t from = t.at(side % 3);
    const std::uint32_t to = t.at((side + 1) % 3);
    const bool is_up = (from < to) != (found.is_turned[triangle] != 0);
    sides.push_back({shell, std::min(from, to), std::max(from, to), is_up ? 1 : -1});
  }
  std::ranges::sort(
      sides, {}, [](const EdgeSide& side) { return std::tuple(side.shell, side.low, side.high); });
  for (std::size_t i = 0; i < sides.size();) {
    int sum = 0;
    const EdgeSide& first = sides[i];
    for (; i < sides.size() && sides[i].shell == first.shell && sides[i].low == first.low &&
           sides[i].high == first.high;
         ++i) {
      sum += sides[i].way;
    }
    if (sum != 0) {
      result[first.shell] = 1;
    }
  }
  return result;
}

}  // namespace

OpenShells FindOpenShells(const Mesh& mesh, std::span<const Side> across,
                          std::span<const std::uint32_t> chosen, const Vec3d& size,
                          MemoryBudget& memory, const std::function<void()>& check) {
  const Shells found = FindShells(mesh.vertices(), mesh.triangles(), across, memory, check);
  std::vector<std::uint8_t> is_chosen(found.shells.size(), chosen.empty() ? 1 : 0);
  for (const std::uint32_t triangle : chosen) {
    if (triangle < found.numbers.size()) {
      is_chosen[found.numbers[triangle]] = 1;
    }
  }
  const std::vector<std::uint8_t> is_open = FindOpen(mesh, found, across, memory);
  OpenShells result;
  result.shells.assign(found.numbers.begin(), found.numbers.end());
  constexpr auto kNone = std::numeric_limits<std::uint32_t>::max();
  std::vector<std::uint32_t> places(mesh.triangles().size(), kNone);
  for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i) {
    const Shells::Shell& shell = found.shells[found.numbers[i]];
    if (is_open[found.numbers[i]] == 0 || is_chosen[found.numbers[i]] == 0) {
      continue;
    }
    if (shell.is_one_sided) {
      result.one_sided.push_back(i);
    }
    // As most of its triangles do.
    const bool most_turn = shell.turned_area_mm2 > shell.area_mm2 / 2;
    Triangle t = mesh.triangles()[i];
    if ((found.is_turned[i] != 0) != most_turn) {
      std::swap(t[1], t[2]);
    }
    places[i] = static_cast<std::uint32_t>(result.triangles.size());
    result.triangles.push_back(i);
    result.corners.push_back(t);
  }
  check();
  if (BendsToFront(mesh, result, across, places, size)) {
    for (Triangle& t : result.corners) {
      std::swap(t[1], t[2]);
    }
  }
  return result;
}

HollowSide HollowSideOf(const Mesh& mesh, const OpenShells& shells) {
  HollowSide result;
  constexpr Vec3d kUnit = {1, 1, 1};
  double area = 0;
  Vec3d middle;
  for (const Triangle& t : shells.corners) {
    const auto p = PlacesOf(mesh, t, kUnit);
    const double own = Length(Cross(p[1] - p[0], p[2] - p[0]));
    middle = middle + (p[0] + p[1] + p[2]) * (own / 3);
    area += own;
  }
  if (!(area > 0)) {
    return result;
  }
  middle = middle * (1 / area);
  // The nearest place that is on them.
  double least = std::numeric_limits<double>::infinity();
  for (const Triangle& t : shells.corners) {
    const auto p = PlacesOf(mesh, t, kUnit);
    const Vec3d place = (p[0] + p[1] + p[2]) * (1.0 / 3);
    if (const double distance = Length(place - middle); distance < least) {
      least = distance;
      result.place = place;
    }
  }
  // A single small triangle of a scan may face anywhere.
  constexpr double kPartOfSize = 0.05;
  const double reach = kPartOfSize * Length(mesh.bounds().maximum - mesh.bounds().minimum);
  Vec3d sum;
  for (const Triangle& t : shells.corners) {
    const auto p = PlacesOf(mesh, t, kUnit);
    if (Length((p[0] + p[1] + p[2]) * (1.0 / 3) - result.place) <= reach) {
      sum = sum + Cross(p[1] - p[0], p[2] - p[0]);
    }
  }
  if (Length(sum) > 0) {
    result.direction = Normalized(sum) * -1.0;
  }
  return result;
}

}  // namespace mulciber
