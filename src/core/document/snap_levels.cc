#include "core/document/snap_levels.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <map>
#include <utility>

namespace mulciber {
namespace {

// Places that are nearer to each other than this are one. In millimeters.
constexpr double kSame = 1e-3;

struct FlatPlaces {
  // The area at each place, which is counted in steps of kSame.
  std::array<std::map<std::int64_t, double>, 3> areas;
};

void AddFlatPlaces(const Object& object, const Matrix4& world, FlatPlaces& flat) {
  constexpr double kSquare = 0.999999;
  for (const Part& part : object.parts) {
    if (part.role != PartRole::kNormal) {
      continue;
    }
    const Matrix4 to_world = world * part.transform;
    std::vector<Vec3d> places;
    places.reserve(part.mesh->vertices().size());
    for (const Vec3f& vertex : part.mesh->vertices()) {
      places.push_back(to_world.TransformPoint(ToDouble(vertex)));
    }
    for (const Triangle& triangle : part.mesh->triangles()) {
      const Vec3d& corner = places[triangle[0]];
      const Vec3d normal = Cross(places[triangle[1]] - corner, places[triangle[2]] - corner);
      const double length = Length(normal);
      for (const Axis axis : {Axis::kX, Axis::kY, Axis::kZ}) {
        if (std::abs(Dot(normal, Direction(axis))) > kSquare * length) {
          const double place = Dot(corner, Direction(axis));
          flat.areas.at(static_cast<std::size_t>(axis))[std::llround(place / kSame)] += length / 2;
        }
      }
    }
  }
}

double GapBetween(const Bounds& a, const Bounds& b) {
  const auto apart = [](double a_low, double a_high, double b_low, double b_high) {
    return std::max({0.0, b_low - a_high, a_low - b_high});
  };
  return Length({apart(a.minimum.x, a.maximum.x, b.minimum.x, b.maximum.x),
                 apart(a.minimum.y, a.maximum.y, b.minimum.y, b.maximum.y),
                 apart(a.minimum.z, a.maximum.z, b.minimum.z, b.maximum.z)});
}

}  // namespace

SnapLevels FindSnapLevels(const Scene& scene, const Selection& left_out) {
  // Small ones would be in the way of the others.
  constexpr double kLeastPart = 0.02;
  constexpr std::size_t kMostSteps = 16;
  SnapLevels result;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const InstanceId id{object.id, i};
      const auto bounds =
          left_out.contains(id) ? std::optional<Bounds>() : ExactBounds(scene, {id});
      if (!bounds) {
        continue;
      }
      const Bounds& box = *bounds;
      const std::size_t other = result.others.size();
      result.others.push_back(box);
      FlatPlaces flat;
      AddFlatPlaces(object, scene.WorldTransform(object.instances[i]), flat);
      const Vec3d size = box.size();
      const std::array across = {size.y * size.z, size.x * size.z, size.x * size.y};
      for (const Axis axis : {Axis::kX, Axis::kY, Axis::kZ}) {
        const auto number = static_cast<std::size_t>(axis);
        const Vec3d along = Direction(axis);
        const double low = Dot(box.minimum, along);
        const double high = Dot(box.maximum, along);
        std::vector<SnapLevels::Level>& levels = result.along.at(number);
        levels.push_back({low, other});
        levels.push_back({high, other});
        levels.push_back({(low + high) / 2, other, true});
        std::vector<std::pair<double, double>> steps;  // Area and place.
        for (const auto& [place, area] : flat.areas.at(number)) {
          const double here = static_cast<double>(place) * kSame;
          if (area >= kLeastPart * across.at(number) && here > low + 2 * kSame &&
              here < high - 2 * kSame) {
            steps.emplace_back(area, here);
          }
        }
        std::ranges::sort(steps, std::ranges::greater{});
        steps.resize(std::min(steps.size(), kMostSteps));
        for (const auto& step : steps) {
          levels.push_back({step.second, other});
        }
      }
    }
  }
  return result;
}

std::optional<LevelSnap> SnappedToLevel(const SnapLevels& levels, const Bounds& moved, Axis axis,
                                        double movement, double reach_mm) {
  const Vec3d along = Direction(axis);
  const double low = Dot(moved.minimum, along);
  const double high = Dot(moved.maximum, along);
  const Bounds here{moved.minimum + along * movement, moved.maximum + along * movement};
  std::optional<LevelSnap> result;
  double change = reach_mm;
  double gap = 0;
  const auto offer = [&](const SnapLevels::Level& level, double from) {
    const double candidate = level.place - from;
    const double needed = std::abs(candidate - movement);
    if (needed > change + kSame || needed > reach_mm) {
      return;
    }
    const double distance = GapBetween(here, levels.others[level.other]);
    if (!result || needed < change - kSame || distance < gap) {
      result = LevelSnap{candidate, level};
      change = needed;
      gap = distance;
    }
  };
  for (const SnapLevels::Level& level : levels.along.at(static_cast<std::size_t>(axis))) {
    if (level.is_middle) {
      offer(level, (low + high) / 2);
    } else {
      offer(level, low);
      offer(level, high);
    }
  }
  return result;
}

}  // namespace mulciber
