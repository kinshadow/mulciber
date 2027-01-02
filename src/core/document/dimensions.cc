#include "core/document/dimensions.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <vector>

#include "core/geometry/surface_finder.h"

namespace mulciber {
namespace {

// What is this near to a surface is on it, in the world.
constexpr double kOnSurfaceMm = 0.01;

struct Copy {
  const Object* object = nullptr;
  Matrix4 world;
};

std::optional<Copy> Find(const Scene& scene, const InstanceId& id) {
  const auto object = std::ranges::find(scene.objects, id.object, &Object::id);
  if (object == scene.objects.end() || id.index >= object->instances.size()) {
    return std::nullopt;
  }
  return Copy{&*object, scene.WorldTransform(object->instances[id.index])};
}

// How a direction at a surface changes, so that it stays at a right angle to it.
Vec3d TurnedOutward(const Matrix4& transform, const Vec3d& outward) {
  const std::optional<Matrix4> inverse = transform.Inverse();
  if (!inverse || outward == Vec3d{}) {
    return {};
  }
  const auto along = [&](std::size_t axis) {
    return inverse->at(0, axis) * outward.x + inverse->at(1, axis) * outward.y +
           inverse->at(2, axis) * outward.z;
  };
  const Vec3d turned{along(0), along(1), along(2)};
  return Length(turned) > 0 ? Normalized(turned) : Vec3d{};
}

struct SurfacePlace {
  std::size_t part = 0;
  Vec3d point;  // In the world.
  double distance = std::numeric_limits<double>::infinity();
};

double DistanceTo(const Bounds& bounds, const Vec3d& place) {
  const auto outside = [](double low, double high, double at) {
    return std::max({low - at, at - high, 0.0});
  };
  return Length(Vec3d{outside(bounds.minimum.x, bounds.maximum.x, place.x),
                      outside(bounds.minimum.y, bounds.maximum.y, place.y),
                      outside(bounds.minimum.z, bounds.maximum.z, place.z)});
}

// Looks at every triangle that could be near enough.
SurfacePlace NearestOnCopy(const Copy& copy, const Vec3d& place,
                           double reach = std::numeric_limits<double>::infinity()) {
  SurfacePlace best;
  best.distance = reach;
  for (std::size_t i = 0; i < copy.object->parts.size(); ++i) {
    const Part& part = copy.object->parts[i];
    const Matrix4 to_world = copy.world * part.transform;
    if (DistanceTo(part.mesh->bounds().Transformed(to_world), place) > best.distance) {
      continue;
    }
    const auto& vertices = part.mesh->vertices();
    for (const Triangle& triangle : part.mesh->triangles()) {
      const auto corner = [&](std::size_t k) {
        const Vec3f& vertex = vertices[triangle.at(k)];
        return to_world.TransformPoint({vertex.x, vertex.y, vertex.z});
      };
      const Vec3d on_facet = NearestOnFacet(place, {corner(0), corner(1), corner(2)});
      if (const double distance = Length(on_facet - place); distance < best.distance) {
        best = {i, on_facet, distance};
      }
    }
  }
  return best;
}

bool IsOnSurface(const Copy& copy, const Vec3d& on_surface) {
  const Vec3d place = copy.world.TransformPoint(on_surface);
  return NearestOnCopy(copy, place, kOnSurfaceMm).distance < kOnSurfaceMm;
}

bool HaveSameShape(const Object& a, const Object& b) {
  return std::ranges::equal(a.parts, b.parts, [](const Part& x, const Part& y) {
    return x.mesh == y.mesh && x.transform == y.transform;
  });
}

DimensionEnd Moved(const DimensionEnd& end, const Matrix4& change, const InstanceId& copy) {
  return {copy, change.TransformPoint(end.place), change.TransformPoint(end.on_surface),
          TurnedOutward(change, end.outward)};
}

// Which copy of the object it is now. Some before it may have been deleted.
std::optional<std::size_t> IndexAfter(const Object& before, const Object& after,
                                      std::size_t index) {
  if (after.instances.size() >= before.instances.size()) {
    return index;
  }
  std::size_t next = 0;
  for (std::size_t i = 0; i <= index && next < after.instances.size(); ++i) {
    if (before.instances[i] == after.instances[next]) {
      if (i == index) {
        return next;
      }
      ++next;
    }
  }
  return std::nullopt;
}

// From the old coordinates of an object to its new ones, for what was on one part. Nothing if that
// part has another shape.
std::optional<Matrix4> ChangeOfPart(const Object& before, const Object& after, std::size_t part) {
  const Part& old_part = before.parts[part];
  const std::optional<Matrix4> from_object = old_part.transform.Inverse();
  if (!from_object) {
    return std::nullopt;
  }
  const bool has_place = part < after.parts.size();
  if (has_place && after.parts[part].mesh == old_part.mesh) {
    return after.parts[part].transform * *from_object;
  }
  const auto same = std::ranges::find(after.parts, old_part.mesh, &Part::mesh);
  if (same != after.parts.end()) {
    return same->transform * *from_object;
  }
  if (!has_place) {
    return std::nullopt;
  }
  const std::optional<Primitive>& old_shape = old_part.primitive;
  const std::optional<Primitive>& new_shape = after.parts[part].primitive;
  if (!old_shape || !new_shape || old_shape->shape != new_shape->shape || old_shape->size.x <= 0 ||
      old_shape->size.y <= 0 || old_shape->size.z <= 0) {
    return std::nullopt;
  }
  Matrix4 stretch;
  stretch.at(0, 0) = new_shape->size.x / old_shape->size.x;
  stretch.at(1, 1) = new_shape->size.y / old_shape->size.y;
  stretch.at(2, 2) = new_shape->size.z / old_shape->size.z;
  return after.parts[part].transform * stretch * *from_object;
}

std::optional<DimensionEnd> Follow(const Scene& before, const Scene& after,
                                   const DimensionEnd& end) {
  const std::optional<Copy> old_copy = Find(before, end.copy);
  if (!old_copy) {
    return Find(after, end.copy) ? std::optional(end) : std::nullopt;  // It was just added.
  }
  const auto new_object = std::ranges::find(after.objects, end.copy.object, &Object::id);
  const auto is_attached = [](const Copy& copy, const DimensionEnd& there) {
    return IsOnSurface(copy, there.on_surface);
  };
  if (new_object != after.objects.end()) {
    const auto index = IndexAfter(*old_copy->object, *new_object, end.copy.index);
    const InstanceId id{end.copy.object, index.value_or(0)};
    if (index && HaveSameShape(*old_copy->object, *new_object)) {
      return DimensionEnd{id, end.place, end.on_surface, end.outward};
    }
    if (const auto copy = index ? Find(after, id) : std::nullopt) {
      const Vec3d touched = old_copy->world.TransformPoint(end.on_surface);
      const std::size_t part = NearestOnCopy(*old_copy, touched).part;
      // With its part, or else at the same place in the world. Elsewhere on the object it could
      // only be by chance, and then show a wrong number.
      std::vector<Matrix4> changes;
      if (const auto change = ChangeOfPart(*old_copy->object, *new_object, part)) {
        changes.push_back(*change);
      }
      if (const auto from_world = copy->world.Inverse()) {
        changes.push_back(*from_world * old_copy->world);
      }
      for (const Matrix4& change : changes) {
        const DimensionEnd there = Moved(end, change, id);
        if (is_attached(*copy, there)) {
          return there;
        }
      }
    }
  }
  // In an object that was made from it, such as a group or a piece.
  for (const Object& object : after.objects) {
    const auto old = std::ranges::find(before.objects, object.id, &Object::id);
    if (old != before.objects.end() && HaveSameShape(*old, object)) {
      continue;
    }
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const InstanceId id{object.id, i};
      const Copy copy{&object, after.WorldTransform(object.instances[i])};
      if (const auto from_world = copy.world.Inverse()) {
        const DimensionEnd there = Moved(end, *from_world * old_copy->world, id);
        if (is_attached(copy, there)) {
          return there;
        }
      }
    }
  }
  return std::nullopt;
}

}  // namespace

std::optional<DimensionLine> LineOf(const Scene& scene, const Dimension& dimension) {
  std::array<Vec3d, 2> places;
  std::array<Vec3d, 2> outward;
  for (std::size_t i = 0; i < places.size(); ++i) {
    const DimensionEnd& end = dimension.ends.at(i);
    const auto copy = Find(scene, end.copy);
    if (!copy || copy->object->instances[end.copy.index].is_hidden) {
      return std::nullopt;
    }
    places.at(i) = copy->world.TransformPoint(end.place);
    outward.at(i) = TurnedOutward(copy->world, end.outward);
  }
  DimensionLine result{{places[0], places[1]}, {}};
  constexpr double kParallel = 1 - 1e-6;
  if (dimension.kind == Dimension::Kind::kBetweenPlanes &&
      std::abs(Dot(outward[0], outward[1])) > kParallel) {
    const Vec3d on_plane = places[0] + outward[0] * Dot(places[1] - places[0], outward[0]);
    result.line.on_second = on_plane;
    if (Length(places[1] - on_plane) > kOnSurfaceMm) {
      result.extension = {on_plane, places[1]};
    }
  }
  return result;
}

DimensionEnd MakeDimensionEnd(const Scene& scene, const InstanceId& copy, const Vec3d& place,
                              const Vec3d& outward) {
  const Copy found = Find(scene, copy).value_or(Copy());
  const auto from_world = found.world.Inverse();
  if (found.object == nullptr || !from_world) {
    return {copy, place, place, {}};
  }
  const Vec3d on_surface = NearestOnCopy(found, place).point;
  return {copy, from_world->TransformPoint(place), from_world->TransformPoint(on_surface),
          TurnedOutward(*from_world, outward)};
}

Dimension DimensionBetween(const Scene& scene, const std::array<Feature, 2>& things,
                           const std::array<InstanceId, 2>& owners,
                           const Measurement& measurement) {
  const bool has_planes = measurement.between_planes_mm.has_value();
  const auto outward = [&](std::size_t i) { return has_planes ? things.at(i).direction : Vec3d{}; };
  return {has_planes ? Dimension::Kind::kBetweenPlanes : Dimension::Kind::kDistance,
          {MakeDimensionEnd(scene, owners[0], measurement.nearest.on_first, outward(0)),
           MakeDimensionEnd(scene, owners[1], measurement.nearest.on_second, outward(1))}};
}

std::optional<Dimension> DimensionOf(const Scene& scene, const Feature& thing,
                                     const InstanceId& owner) {
  const auto between = [&](Dimension::Kind kind, const Vec3d& half) {
    return Dimension{kind,
                     {MakeDimensionEnd(scene, owner, thing.point - half),
                      MakeDimensionEnd(scene, owner, thing.point + half)}};
  };
  if (thing.kind == Feature::Kind::kEdge) {
    return between(Dimension::Kind::kDistance, thing.direction * (thing.length / 2));
  }
  if (!thing.uses_middle()) {
    return std::nullopt;
  }
  constexpr double kUpright = 0.9;
  const Vec3d other = std::abs(thing.direction.x) < kUpright ? Vec3d{1, 0, 0} : Vec3d{0, 1, 0};
  const Vec3d across =
      Normalized(other - thing.direction * Dot(other, thing.direction)) * thing.radius;
  return between(Dimension::Kind::kDiameter, across);
}

bool IsAttached(const Scene& scene, const Dimension& dimension) {
  return std::ranges::all_of(dimension.ends, [&](const DimensionEnd& end) {
    const auto copy = Find(scene, end.copy);
    return copy && IsOnSurface(*copy, end.on_surface);
  });
}

Scene WithDimensionsFollowing(const Scene& before, Scene after) {
  std::vector<Dimension> kept;
  for (const Dimension& dimension : after.dimensions) {
    const auto first = Follow(before, after, dimension.ends[0]);
    const auto second = first ? Follow(before, after, dimension.ends[1]) : std::nullopt;
    if (first && second) {
      kept.push_back({dimension.kind, {*first, *second}});
    }
  }
  after.dimensions = std::move(kept);
  return after;
}

Scene WithDimension(const Scene& scene, const Dimension& dimension) {
  Scene result = scene;
  result.dimensions.push_back(dimension);
  return result;
}

Scene WithoutDimension(const Scene& scene, std::size_t index) {
  Scene result = scene;
  if (index < result.dimensions.size()) {
    result.dimensions.erase(result.dimensions.begin() + static_cast<std::ptrdiff_t>(index));
  }
  return result;
}

}  // namespace mulciber
