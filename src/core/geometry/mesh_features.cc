#include "core/geometry/mesh_features.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <optional>
#include <span>
#include <unordered_set>
#include <utility>

#include "core/geometry/joined_vertices.h"

namespace mulciber {
namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();
constexpr double kDegreesPerRadian = 180 / std::numbers::pi;

// Where a surface bends by more than this, there is an edge. Rounder things than 12 sides count as
// round.
const double kCosineOfEdge = std::cos(29.9 / kDegreesPerRadian);
// By less than this, it is flat, or straight.
const double kCosineOfFlat = std::cos(0.5 / kDegreesPerRadian);
// Two edges of a round wall point the same way.
const double kCosineOfParallel = std::cos(0.2 / kDegreesPerRadian);

constexpr std::size_t kMaxSteps = 100'000;  // Along an edge.

struct Circle {
  Vec3d center;
  Vec3d axis;  // Has length 1.
  double radius = 0;

  // How far `point` is from the line of the circle.
  double DistanceTo(const Vec3d& point) const {
    const Vec3d from_center = point - center;
    const double height = Dot(from_center, axis);
    const double across = Length(from_center - axis * height);
    return std::hypot(across - radius, height);
  }
};

// Nothing if the points are on a line.
std::optional<Circle> CircleThrough(const Vec3d& a, const Vec3d& b, const Vec3d& c) {
  const Vec3d ab = b - a;
  const Vec3d ac = c - a;
  const Vec3d normal = Cross(ab, ac);
  const double square = Dot(normal, normal);
  if (square <= 1e-16 * Dot(ab, ab) * Dot(ac, ac)) {
    return std::nullopt;
  }
  const Vec3d to_center =
      (Cross(normal, ab) * Dot(ac, ac) + Cross(ac, normal) * Dot(ab, ab)) * (0.5 / square);
  return Circle{a + to_center, normal * (1 / std::sqrt(square)), Length(to_center)};
}

// Part of a path that is on a circle.
struct Arc {
  Circle circle;
  std::size_t first = 0;  // Numbers of points in the path.
  std::size_t last = 0;
  double sweep_degrees = 0;
};

// Points one after the other. If it is closed, the first isn't there again at the end.
struct Path {
  std::vector<Vec3d> points;
  bool is_closed = false;
};

// The longest part of a path that is on a circle and has the line from point `seed` to the next
// one. Nothing if that isn't enough to be called round.
std::optional<Arc> FindArc(const Path& path, std::size_t seed, double tolerance) {
  constexpr std::size_t kFewestPoints = 5;
  // A smaller part of an oval, or of anything else, would look like one of a circle.
  constexpr double kLeastSweep = 59;
  // In a closed path, the numbers go on, so that an arc can go over the end.
  const std::size_t count = path.points.size();
  if (count < 4) {
    return std::nullopt;
  }
  const std::size_t numbers = path.is_closed ? count * 3 : count;
  const std::size_t start = path.is_closed ? seed + count : seed;
  const auto at = [&](std::size_t number) -> const Vec3d& { return path.points[number % count]; };

  std::optional<Arc> best;
  for (const std::size_t from : {start, start - 1}) {
    if (from >= numbers || from + 2 >= numbers) {
      continue;  // `from` may also have gone below 0.
    }
    std::size_t first = from;
    std::size_t last = from + 2;
    std::optional<Circle> circle = CircleThrough(at(first), at(first + 1), at(last));
    if (!circle) {
      continue;
    }
    // Goes on at both ends. A longer part gives a more exact circle, so it gets longer in steps.
    while (true) {
      const double allowed = tolerance + circle->radius * 1e-4;
      const std::size_t step = last - first;
      const std::size_t old_first = first;
      const std::size_t old_last = last;
      const auto has_room = [&] { return !path.is_closed || last - first + 1 < count; };
      while (first > 0 && old_first - first < step && has_room() &&
             circle->DistanceTo(at(first - 1)) <= allowed) {
        --first;
      }
      while (last + 1 < numbers && last - old_last < step && has_room() &&
             circle->DistanceTo(at(last + 1)) <= allowed) {
        ++last;
      }
      if (first == old_first && last == old_last) {
        break;
      }
      // Three places that are far from each other. All around, the last is beside the first.
      const std::size_t reach = last - first;
      const auto better =
          path.is_closed && reach + 1 == count
              ? CircleThrough(at(first), at(first + count / 3), at(first + count * 2 / 3))
              : CircleThrough(at(first), at(first + reach / 2), at(last));
      if (!better) {
        break;
      }
      circle = better;
    }
    if (last - first + 1 < kFewestPoints) {
      continue;
    }
    Arc arc{*circle, first % count, last % count, 0};
    double sweep = 0;
    double radius = 0;
    for (std::size_t i = first; i <= last; ++i) {
      const Vec3d here = at(i) - circle->center;
      radius += Length(here);
      if (i < last) {
        const Vec3d next = at(i + 1) - circle->center;
        sweep += std::atan2(Length(Cross(here, next)), Dot(here, next)) * kDegreesPerRadian;
      }
    }
    arc.circle.radius = radius / static_cast<double>(last - first + 1);
    const bool is_whole = path.is_closed && last - first + 1 == count;
    arc.sweep_degrees = is_whole ? 360 : sweep;
    if (is_whole) {
      arc.last = arc.first;
    }
    if (arc.sweep_degrees >= kLeastSweep && (!best || arc.sweep_degrees > best->sweep_degrees)) {
      best = arc;
    }
  }
  return best;
}

// The two sides of a face that start or end at `vertex`.
std::array<std::size_t, 2> SidesAt(const Triangle& face, std::uint32_t vertex) {
  const std::size_t corner = face[0] == vertex ? 0 : face[1] == vertex ? 1 : 2;
  return {corner, (corner + 2) % 3};
}

double DistanceToSegment(const Vec3d& point, const Vec3d& a, const Vec3d& b) {
  const Vec3d along = b - a;
  const double square = Dot(along, along);
  const double place = square > 0 ? std::clamp(Dot(point - a, along) / square, 0.0, 1.0) : 0;
  return Length(point - (a + along * place));
}

}  // namespace

// Answers one question about a mesh.
class FeatureFinder {
 public:
  FeatureFinder(const MeshFeatures& features, const Matrix4& world)
      : mesh_(*features.mesh_),
        faces_(features.faces_),
        neighbors_(features.neighbors_),
        world_(world) {
    const Vec3d x = world.TransformVector({1, 0, 0});
    const Vec3d y = world.TransformVector({0, 1, 0});
    const Vec3d z = world.TransformVector({0, 0, 1});
    outside_ = Dot(Cross(x, y), z) < 0 ? -1 : 1;
    // Files often have only a few digits.
    tolerance_ = 1e-3 + 1e-5 * Length(mesh_.bounds().Transformed(world).size());
  }

  Feature At(std::uint32_t face, const Vec3d& point, double reach, bool only_points) const {
    const Region region = FlatRegion(face);
    if (const auto corner = CornerNear(region, point, reach)) {
      return *corner;
    }
    if (only_points) {
      return PointFeature(Feature::Kind::kPoint, point);
    }
    if (const auto edge = EdgeNear(region, point, reach)) {
      return *edge;
    }
    if (const auto round = RoundAt(region)) {
      return *round;
    }
    return FlatFace(region, point);
  }

 private:
  // One side of one face.
  struct Side {
    std::uint32_t face = 0;
    std::size_t number = 0;
  };
  // Faces beside each other that are in one plane.
  struct Region {
    std::vector<std::uint32_t> faces;
    std::vector<Side> border;
    Vec3d normal;
  };

  Vec3d Place(std::uint32_t vertex) const {
    return world_.TransformPoint(ToDouble(mesh_.vertices()[vertex]));
  }
  Facet FacetOf(std::uint32_t face) const {
    return {Place(faces_[face][0]), Place(faces_[face][1]), Place(faces_[face][2])};
  }
  std::uint32_t From(const Side& side) const { return faces_[side.face].at(side.number); }
  std::uint32_t To(const Side& side) const { return faces_[side.face].at((side.number + 1) % 3); }
  std::uint32_t Beyond(const Side& side) const { return neighbors_[side.face].at(side.number); }

  // Outward. 0 if the face has no area.
  Vec3d Normal(std::uint32_t face) const {
    const Facet corners = FacetOf(face);
    const Vec3d ab = corners[1] - corners[0];
    const Vec3d ac = corners[2] - corners[0];
    const Vec3d normal = Cross(ab, ac);
    const double length = Length(normal);
    return length > 1e-9 * Length(ab) * Length(ac) ? normal * (outside_ / length) : Vec3d{};
  }

  bool IsEdge(const Side& side) const {
    const std::uint32_t beyond = Beyond(side);
    return beyond == kNone || Dot(Normal(side.face), Normal(beyond)) < kCosineOfEdge;
  }

  Region FlatRegion(std::uint32_t seed) const {
    Region result{{seed}, {}, Normal(seed)};
    const Vec3d origin = Place(faces_[seed][0]);
    std::unordered_set<std::uint32_t> seen = {seed};
    const auto belongs = [&](std::uint32_t face) {
      const Vec3d normal = Normal(face);
      if (normal != Vec3d{} && Dot(normal, result.normal) < kCosineOfFlat) {
        return false;
      }
      return std::ranges::all_of(FacetOf(face), [&](const Vec3d& corner) {
        return std::abs(Dot(corner - origin, result.normal)) <= tolerance_;
      });
    };
    for (std::size_t i = 0; i < result.faces.size(); ++i) {
      for (std::size_t number = 0; number < 3; ++number) {
        const Side side{result.faces[i], number};
        const std::uint32_t beyond = Beyond(side);
        if (beyond != kNone && !seen.contains(beyond) && belongs(beyond)) {
          seen.insert(beyond);
          result.faces.push_back(beyond);
        }
        if (beyond == kNone || !seen.contains(beyond)) {
          result.border.push_back(side);
        }
      }
    }
    return result;
  }

  // The other ends of the edges at a vertex, without those that go to `except`. `face` is one that
  // has the vertex.
  std::vector<Side> EdgesAt(std::uint32_t vertex, std::uint32_t face, std::uint32_t except) const {
    std::vector<Side> result;
    const auto add = [&](const Side& side) {
      const std::uint32_t other = From(side) == vertex ? To(side) : From(side);
      const bool is_known = std::ranges::any_of(
          result, [&](const Side& known) { return From(known) == other || To(known) == other; });
      if (other != except && !is_known && IsEdge(side)) {
        result.push_back(side);
      }
    };
    // Goes around the vertex. If the way ends at a hole, the rest is found the other way around.
    for (std::size_t way = 0; way < 2; ++way) {
      Side side{face, SidesAt(faces_[face], vertex).at(way)};
      for (std::size_t step = 0; step < kMaxSteps; ++step) {
        add(side);
        const std::uint32_t beyond = Beyond(side);
        if (beyond == kNone) {
          break;
        }
        if (beyond == face) {
          return result;
        }
        const std::uint32_t other = From(side) == vertex ? To(side) : From(side);
        const std::array<std::size_t, 2> sides = SidesAt(faces_[beyond], vertex);
        const Side first{beyond, sides[0]};
        const bool came_through_first = From(first) == other || To(first) == other;
        side = {beyond, came_through_first ? sides[1] : sides[0]};
      }
    }
    return result;
  }

  static Feature PointFeature(Feature::Kind kind, const Vec3d& point) {
    Feature result;
    result.kind = kind;
    result.point = point;
    result.surface = {{point, point, point}};
    return result;
  }

  // Whether an edge goes on straight, or bends only a little.
  static double CosineOfBend(const Vec3d& before, const Vec3d& at, const Vec3d& after) {
    const Vec3d in = at - before;
    const Vec3d out = after - at;
    const double lengths = Length(in) * Length(out);
    return lengths > 0 ? Dot(in, out) / lengths : 1;
  }

  bool IsCorner(std::uint32_t vertex, std::uint32_t face) const {
    const std::vector<Side> edges = EdgesAt(vertex, face, kNone);
    if (edges.size() != 2) {
      return !edges.empty();
    }
    const auto other = [&](const Side& side) {
      return Place(From(side) == vertex ? To(side) : From(side));
    };
    return CosineOfBend(other(edges[0]), Place(vertex), other(edges[1])) < kCosineOfEdge;
  }

  std::optional<Feature> CornerNear(const Region& region, const Vec3d& point, double reach) const {
    std::vector<std::pair<double, Side>> sides;
    for (const Side& side : region.border) {
      if (!IsEdge(side)) {
        continue;
      }
      // The other end is the start of another side, or of one that isn't an edge.
      for (const Side& at : {side, Side{side.face, (side.number + 1) % 3}}) {
        const double distance = Length(Place(From(at)) - point);
        if (distance <= reach) {
          sides.emplace_back(distance, at);
        }
      }
    }
    std::ranges::sort(sides, {}, &std::pair<double, Side>::first);
    for (const auto& [distance, side] : sides) {
      if (IsCorner(From(side), side.face)) {
        return PointFeature(Feature::Kind::kCorner, Place(From(side)));
      }
    }
    return std::nullopt;
  }

  std::optional<Feature> EdgeNear(const Region& region, const Vec3d& point, double reach) const {
    std::optional<Side> nearest;
    double distance = reach;
    for (const Side& side : region.border) {
      const double here = DistanceToSegment(point, Place(From(side)), Place(To(side)));
      if (here <= distance && IsEdge(side)) {
        distance = here;
        nearest = side;
      }
    }
    if (!nearest) {
      return std::nullopt;
    }
    std::size_t seed = 0;
    const Path path = FollowEdge(*nearest, seed);
    if (const auto arc = FindArc(path, seed, tolerance_)) {
      return CircleFeature(path, *arc);
    }
    return StraightEdge(path, seed);
  }

  // Everything that an edge goes on to without ending or turning sharply. The line from point
  // `seed` to the next is `start`.
  Path FollowEdge(const Side& start, std::size_t& seed) const {
    Path result;
    const std::uint32_t first = From(start);
    const std::uint32_t second = To(start);
    const auto follow = [&](std::uint32_t before, std::uint32_t at, std::vector<Vec3d>& points) {
      std::uint32_t face = start.face;
      for (std::size_t step = 0; step < kMaxSteps; ++step) {
        const std::vector<Side> edges = EdgesAt(at, face, before);
        if (edges.size() != 1) {
          return false;
        }
        const Side& next = edges.front();
        const std::uint32_t after = From(next) == at ? To(next) : From(next);
        if (CosineOfBend(Place(before), Place(at), Place(after)) < kCosineOfEdge) {
          return false;
        }
        if (at == first) {
          return true;  // All around.
        }
        points.push_back(Place(after));
        before = at;
        at = after;
        face = next.face;
      }
      return false;
    };
    std::vector<Vec3d> after;
    result.is_closed = follow(first, second, after);
    if (result.is_closed) {
      // It came back to the first point, which is there already.
      after.pop_back();
    } else {
      // Backward from the first one. The check for a circle can't be true here.
      std::vector<Vec3d> before;
      FollowBackward(second, first, start.face, before);
      result.points.assign(before.rbegin(), before.rend());
    }
    seed = result.points.size();
    result.points.push_back(Place(first));
    result.points.push_back(Place(second));
    result.points.insert(result.points.end(), after.begin(), after.end());
    return result;
  }

  void FollowBackward(std::uint32_t before, std::uint32_t at, std::uint32_t face,
                      std::vector<Vec3d>& points) const {
    for (std::size_t step = 0; step < kMaxSteps; ++step) {
      const std::vector<Side> edges = EdgesAt(at, face, before);
      if (edges.size() != 1) {
        return;
      }
      const Side& next = edges.front();
      const std::uint32_t after = From(next) == at ? To(next) : From(next);
      if (CosineOfBend(Place(before), Place(at), Place(after)) < kCosineOfEdge) {
        return;
      }
      points.push_back(Place(after));
      before = at;
      at = after;
      face = next.face;
    }
  }

  static void AddLine(Feature& feature, const Vec3d& from, const Vec3d& to) {
    feature.outline.push_back({from, to});
    feature.surface.push_back({from, to, to});
  }

  static Feature CircleFeature(const Path& path, const Arc& arc) {
    Feature result;
    result.kind = Feature::Kind::kCircle;
    result.point = arc.circle.center;
    result.direction = arc.circle.axis;
    result.radius = arc.circle.radius;
    result.sweep_degrees = arc.sweep_degrees;
    const std::size_t count = path.points.size();
    std::size_t i = arc.first;
    do {
      const std::size_t next = (i + 1) % count;
      AddLine(result, path.points[i], path.points[next]);
      i = next;
    } while (i != arc.last);
    return result;
  }

  static Feature StraightEdge(const Path& path, std::size_t seed) {
    std::size_t first = seed;
    std::size_t last = seed + 1;
    const auto is_straight = [&](std::size_t at) {
      return CosineOfBend(path.points[at - 1], path.points[at], path.points[at + 1]) >=
             kCosineOfFlat;
    };
    while (first > 0 && is_straight(first)) {
      --first;
    }
    while (last + 1 < path.points.size() && is_straight(last)) {
      ++last;
    }
    Feature result;
    result.kind = Feature::Kind::kEdge;
    const Vec3d along = path.points[last] - path.points[first];
    result.point = path.points[first] + along * 0.5;
    result.length = Length(along);
    if (result.length > 0) {
      result.direction = along * (1 / result.length);
    }
    AddLine(result, path.points[first], path.points[last]);
    return result;
  }

  Feature FlatFace(const Region& region, const Vec3d& point) const {
    Feature result;
    result.kind = Feature::Kind::kFace;
    result.point = point;
    // Over all of them, since the direction of a small one isn't exact.
    Vec3d sum;
    for (const std::uint32_t face : region.faces) {
      const Facet corners = FacetOf(face);
      const Vec3d cross = Cross(corners[1] - corners[0], corners[2] - corners[0]);
      sum = sum + cross * (outside_ / 2);
      result.area += Length(cross) / 2;
      result.surface.push_back(corners);
    }
    if (sum != Vec3d{}) {
      result.direction = Normalized(sum);
    }
    for (const Side& side : region.border) {
      result.outline.push_back({Place(From(side)), Place(To(side))});
    }
    return result;
  }

  // The sides through which a round wall may go on: they aren't edges, and are parallel to `axis`.
  std::vector<Side> SoftSides(const Region& region, const std::optional<Vec3d>& axis) const {
    std::vector<Side> result;
    for (const Side& side : region.border) {
      if (IsEdge(side)) {
        continue;
      }
      const Vec3d along = Place(To(side)) - Place(From(side));
      const double length = Length(along);
      if (length > 0 && (!axis || std::abs(Dot(along, *axis)) >= kCosineOfParallel * length)) {
        result.push_back(side);
      }
    }
    return result;
  }

  // A round wall consists of flat strips that go along the axis. Seen along it, they are the lines
  // of a circle.
  std::optional<Feature> RoundAt(const Region& seed) const {
    // The longest side tells the direction most exactly.
    std::vector<Side> sides = SoftSides(seed, std::nullopt);
    const auto length_of = [&](const Side& side) {
      return Length(Place(To(side)) - Place(From(side)));
    };
    if (sides.empty()) {
      return std::nullopt;
    }
    const Side longest = *std::ranges::max_element(sides, {}, length_of);
    const Vec3d axis = Normalized(Place(To(longest)) - Place(From(longest)));
    const auto flatten = [&](const Vec3d& place) { return place - axis * Dot(place, axis); };

    std::unordered_set<std::uint32_t> seen(seed.faces.begin(), seed.faces.end());
    std::vector<Region> strips = {seed};
    // Goes on through `side` as far as there are strips. True if that was all around.
    const auto follow = [&](Side side, std::vector<Region>& found, std::vector<Vec3d>& points) {
      for (std::size_t step = 0; step < kMaxSteps; ++step) {
        const Vec3d corner = flatten(Place(From(side)));
        points.push_back(corner);
        if (seen.contains(Beyond(side))) {
          return true;
        }
        Region next = FlatRegion(Beyond(side));
        seen.insert(next.faces.begin(), next.faces.end());
        const std::vector<Side> on = SoftSides(next, axis);
        found.push_back(std::move(next));
        // The strip has sides on the line that it was entered through, and on another.
        const auto away = std::ranges::find_if(on, [&](const Side& other) {
          return Length(flatten(Place(From(other))) - corner) > tolerance_;
        });
        if (away == on.end()) {
          return false;
        }
        side = *away;
      }
      return false;
    };

    std::vector<Region> found;
    std::vector<Vec3d> points;
    Path path;
    path.is_closed = follow(longest, found, points);
    std::size_t seed_line = 0;
    if (path.is_closed) {
      // The last point is the other side of the seed. The line from there to the first is its own.
      path.points = points;
      seed_line = points.size() - 1;
      strips = found;
      strips.push_back(seed);
    } else {
      const std::vector<Side> on = SoftSides(seed, axis);
      const auto other = std::ranges::find_if(on, [&](const Side& side) {
        return Length(flatten(Place(From(side))) - points.front()) > tolerance_;
      });
      if (other == on.end()) {
        // The first or last strip. Its other side is an edge, at the corner farthest away.
        points.insert(points.begin(), FarthestFrom(seed, points.front(), flatten));
      } else {
        std::vector<Region> before;
        std::vector<Vec3d> points_before;
        follow(*other, before, points_before);
        EndPath(before, points_before, flatten);
        points.insert(points.begin(), points_before.rbegin(), points_before.rend());
        strips.insert(strips.begin(), before.rbegin(), before.rend());
        seed_line = before.size();
      }
      strips.insert(strips.end(), found.begin(), found.end());
      EndPath(found, points, flatten);
      path.points = std::move(points);
    }
    const auto arc = FindArc(path, seed_line, tolerance_);
    return arc ? std::optional(RoundFeature(path, strips, *arc, axis)) : std::nullopt;
  }

  template <typename Flatten>
  Vec3d FarthestFrom(const Region& strip, const Vec3d& point, const Flatten& flatten) const {
    Vec3d result = point;
    for (const std::uint32_t face : strip.faces) {
      for (const Vec3d& corner : FacetOf(face)) {
        const Vec3d here = flatten(corner);
        if (Length(here - point) > Length(result - point)) {
          result = here;
        }
      }
    }
    return result;
  }

  // Adds where the last strip ends, unless there is none.
  template <typename Flatten>
  void EndPath(const std::vector<Region>& strips, std::vector<Vec3d>& points,
               const Flatten& flatten) const {
    if (!strips.empty() && points.size() == strips.size()) {
      points.push_back(FarthestFrom(strips.back(), points.back(), flatten));
    }
  }

  // Strip i goes from point i to the next one.
  Feature RoundFeature(const Path& path, const std::vector<Region>& strips, const Arc& arc,
                       const Vec3d& axis) const {
    Feature result;
    result.kind = Feature::Kind::kRound;
    result.direction = axis;
    result.radius = arc.circle.radius;
    result.sweep_degrees = arc.sweep_degrees;
    double lowest = std::numeric_limits<double>::infinity();
    double highest = -lowest;
    const std::size_t count = path.points.size();
    std::vector<std::size_t> used;
    std::size_t i = arc.first;
    do {
      used.push_back(i);
      i = (i + 1) % count;
    } while (i != arc.last);
    for (const std::size_t strip : used) {
      if (strip >= strips.size()) {
        continue;
      }
      for (const std::uint32_t face : strips[strip].faces) {
        const Facet corners = FacetOf(face);
        for (const Vec3d& corner : corners) {
          lowest = std::min(lowest, Dot(corner, axis));
          highest = std::max(highest, Dot(corner, axis));
        }
        result.surface.push_back(corners);
      }
    }
    result.length = highest - lowest;
    result.point = arc.circle.center + axis * ((lowest + highest) / 2);
    const Vec3d on_wall = path.points[arc.first] - arc.circle.center;
    result.is_hole = Dot(strips[arc.first].normal, on_wall) < 0;
    for (const double height : {lowest, highest}) {
      for (const std::size_t line : used) {
        result.outline.push_back(
            {path.points[line] + axis * height, path.points[(line + 1) % count] + axis * height});
      }
    }
    return result;
  }

  const Mesh& mesh_;
  const std::vector<Triangle>& faces_;
  const std::vector<std::array<std::uint32_t, 3>>& neighbors_;
  Matrix4 world_;
  double outside_ = 1;  // -1 if `world` mirrors.
  double tolerance_ = 0;
};

MeshFeatures::MeshFeatures(MeshPtr mesh) : mesh_(std::move(mesh)) {
  const std::vector<std::uint32_t> joined = JoinVertices(mesh_->vertices());
  faces_.reserve(mesh_->triangles().size());
  for (const Triangle& triangle : mesh_->triangles()) {
    faces_.push_back({joined[triangle[0]], joined[triangle[1]], joined[triangle[2]]});
  }
  neighbors_.assign(faces_.size(), {kNone, kNone, kNone});

  // Sides in groups by their lower vertex, which is much faster than sorting them all.
  struct Side {
    std::uint32_t other = 0;
    std::uint32_t face = 0;
    std::uint32_t number = 0;
  };
  std::vector<std::size_t> starts(joined.size() + 1);
  const auto for_each = [&](const auto& use) {
    for (std::size_t face = 0; face < faces_.size(); ++face) {
      for (std::uint32_t number = 0; number < 3; ++number) {
        const std::uint32_t from = faces_[face].at(number);
        const std::uint32_t to = faces_[face].at((number + 1) % 3);
        // Faces whose corners lie on each other have no neighbors.
        if (from != to) {
          use(std::min(from, to),
              Side{std::max(from, to), static_cast<std::uint32_t>(face), number});
        }
      }
    }
  };
  for_each([&](std::uint32_t vertex, const Side&) { ++starts[vertex + 1]; });
  for (std::size_t i = 1; i < starts.size(); ++i) {
    starts[i] += starts[i - 1];
  }
  std::vector<Side> sides(starts.back());
  std::vector<std::size_t> next(starts.begin(), starts.end() - 1);
  for_each([&](std::uint32_t vertex, const Side& side) { sides[next[vertex]++] = side; });
  for (std::size_t vertex = 0; vertex < joined.size(); ++vertex) {
    std::span<Side> rest =
        std::span(sides).subspan(starts[vertex], starts[vertex + 1] - starts[vertex]);
    std::ranges::sort(rest, {}, &Side::other);
    while (!rest.empty()) {
      std::size_t count = 1;
      while (count < rest.size() && rest[count].other == rest[0].other) {
        ++count;
      }
      if (count == 2 && rest[0].face != rest[1].face) {
        neighbors_[rest[0].face].at(rest[0].number) = rest[1].face;
        neighbors_[rest[1].face].at(rest[1].number) = rest[0].face;
      }
      rest = rest.subspan(count);
    }
  }
}

Feature MeshFeatures::At(std::size_t triangle, const Vec3d& point, const Matrix4& world,
                         double reach_mm) const {
  return FeatureFinder(*this, world)
      .At(static_cast<std::uint32_t>(triangle), point, reach_mm, false);
}

Feature MeshFeatures::PointAt(std::size_t triangle, const Vec3d& point, const Matrix4& world,
                              double reach_mm) const {
  return FeatureFinder(*this, world)
      .At(static_cast<std::uint32_t>(triangle), point, reach_mm, true);
}

}  // namespace mulciber
