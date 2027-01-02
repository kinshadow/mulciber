#include "core/document/thread_place.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <span>
#include <vector>

#include "core/document/printed_surface.h"
#include "core/geometry/nearest.h"

namespace mulciber {
namespace {

// Adds up how large each triangle looks from there. That also works if parts lie in each other.
bool IsInMaterial(std::span<const Facet> facets, const Vec3d& place) {
  double sum = 0;
  for (const Facet& facet : facets) {
    const Vec3d a = facet[0] - place;
    const Vec3d b = facet[1] - place;
    const Vec3d c = facet[2] - place;
    const double la = Length(a);
    const double lb = Length(b);
    const double lc = Length(c);
    sum += 2 * std::atan2(Dot(a, Cross(b, c)),
                          la * lb * lc + Dot(a, b) * lc + Dot(b, c) * la + Dot(c, a) * lb);
  }
  return sum > 2 * std::numbers::pi;
}

}  // namespace

std::optional<RoundWall> FindRoundWall(const Scene& scene, const InstanceId& copy,
                                       const Feature& round, const Vec3d& clicked) {
  constexpr double kAround = 350;
  const auto object = std::ranges::find(scene.objects, copy.object, &Object::id);
  if (round.kind != Feature::Kind::kRound || round.sweep_degrees < kAround ||
      object == scene.objects.end() || copy.index >= object->instances.size()) {
    return std::nullopt;
  }
  std::vector<Facet> facets;
  AddPrintedSurface(*object, scene.WorldTransform(object->instances[copy.index]), facets);
  const Vec3d side = Normalized(
      Cross(round.direction, std::abs(round.direction.x) < 0.5 ? Vec3d{1, 0, 0} : Vec3d{0, 1, 0}));
  // Just behind an end: inside of a hole, or what a pin stands on.
  const auto is_open = [&](double way) {
    constexpr double kBehindMm = 0.05;
    constexpr double kOutside = 1.05;
    constexpr double kInside = 0.5;
    const Vec3d place = round.point + round.direction * (way * (round.length / 2 + kBehindMm)) +
                        side * (round.radius * (round.is_hole ? kInside : kOutside));
    return !IsInMaterial(facets, place);
  };
  const bool is_open_ahead = is_open(1);
  const bool is_open_behind = is_open(-1);
  const bool is_nearer_ahead = Dot(clicked - round.point, round.direction) >= 0;
  const double way = is_open_ahead == is_open_behind ? (is_nearer_ahead ? 1 : -1)
                     : is_open_ahead                 ? 1
                                                     : -1;
  return RoundWall{.start = {.point = round.point + round.direction * (way * round.length / 2),
                             .outward = round.direction * way},
                   .length = round.length,
                   .width = 2 * round.radius,
                   .is_hole = round.is_hole,
                   .is_open_at_start = way > 0 ? is_open_ahead : is_open_behind,
                   .is_open_at_end = way > 0 ? is_open_behind : is_open_ahead};
}

}  // namespace mulciber
