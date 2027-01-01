#include "shown_places.h"

#include <utility>

#include "core/document/screw_place.h"

namespace mulciber {

std::optional<MarkedPlace> PlaceAround(std::span<const Facet> facets) {
  if (facets.empty()) {
    return std::nullopt;
  }
  const Vec3d start = facets.front().front();
  MarkedPlace result{.bounds = {start, start}, .facing = {}};
  for (const auto& [a, b, c] : facets) {
    for (const Vec3d& corner : {a, b, c}) {
      result.bounds = result.bounds.MergedWith({corner, corner});
    }
    result.facing = result.facing + Cross(b - a, c - a);
  }
  return result;
}

std::vector<std::array<Vec3d, 2>> ArrowLines(const Vec3d& start, const Vec3d& way, double length) {
  const Matrix4 frame = ScrewToWorld({start, way});
  const auto place = [&](double x, double y, double z) {
    return frame.TransformPoint({x * length, y * length, z * length});
  };
  constexpr double kHead = 0.2;
  constexpr double kHeadWidth = 0.08;
  std::vector<std::array<Vec3d, 2>> result = {{place(0, 0, 0), place(0, 0, 1)}};
  for (const auto& [x, y] :
       {std::pair(1, 0), std::pair(-1, 0), std::pair(0, 1), std::pair(0, -1)}) {
    result.push_back({place(0, 0, 1), place(x * kHeadWidth, y * kHeadWidth, 1 - kHead)});
  }
  return result;
}

}  // namespace mulciber
