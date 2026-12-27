#include "core/document/measure.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <utility>
#include <vector>

namespace mulciber {
namespace {

constexpr double kDegreesPerRadian = 180 / std::numbers::pi;
constexpr double kParallelDegrees = 0.05;

// Calls `use` with each part that will be printed, and where it is in the world.
template <typename Use>
void ForEachPart(const Scene& scene, const InstanceId& id, const Use& use) {
  const auto object = std::ranges::find(scene.objects, id.object, &Object::id);
  if (object == scene.objects.end() || id.index >= object->instances.size()) {
    return;
  }
  const Matrix4 world = scene.WorldTransform(object->instances[id.index]);
  for (const Part& part : object->parts) {
    use(part, world * part.transform);
  }
}

std::vector<Facet> SurfaceOf(const Scene& scene, const InstanceId& id) {
  std::vector<Facet> result;
  ForEachPart(scene, id, [&result](const Part& part, const Matrix4& world) {
    if (part.role != PartRole::kNormal) {
      return;
    }
    std::vector<Vec3d> places;
    places.reserve(part.mesh->vertices().size());
    for (const Vec3f& vertex : part.mesh->vertices()) {
      places.push_back(world.TransformPoint(ToDouble(vertex)));
    }
    result.reserve(result.size() + part.mesh->triangles().size());
    for (const Triangle& triangle : part.mesh->triangles()) {
      result.push_back({places[triangle[0]], places[triangle[1]], places[triangle[2]]});
    }
  });
  return result;
}

bool IsAxis(const Feature& feature) {
  return feature.kind == Feature::Kind::kRound && feature.uses_middle();
}

// What distances to a feature are measured to.
std::vector<Facet> PlacesOf(const Feature& feature) {
  if (!feature.uses_middle()) {
    return feature.surface;
  }
  const Vec3d half = feature.direction * (feature.length / 2);
  return {{feature.point - half, feature.point + half, feature.point + half}};
}

Vec3d OnAxis(const Feature& axis, const Vec3d& point) {
  return axis.point + axis.direction * Dot(axis.direction, point - axis.point);
}

// The angle between two lines, from 0 to 90.
double AngleBetween(const Vec3d& a, const Vec3d& b) {
  return std::atan2(Length(Cross(a, b)), std::abs(Dot(a, b))) * kDegreesPerRadian;
}

// For holes, a person wants the distance between their middles, also if one is higher.
std::optional<NearestPoints> NearestToAxis(const Feature& axis, const Feature& other) {
  const bool is_place = other.kind == Feature::Kind::kPoint ||
                        other.kind == Feature::Kind::kCorner ||
                        (other.kind == Feature::Kind::kCircle && other.uses_middle());
  if (is_place || (IsAxis(other) && AngleBetween(axis.direction, other.direction) < 0.1)) {
    return NearestPoints{OnAxis(axis, other.point), other.point};
  }
  return std::nullopt;
}

// Between parallel faces that are opposite each other, the shortest line can be anywhere. A person
// expects it where one of them was clicked.
std::optional<NearestPoints> SquareToFaces(const Feature& a, const Feature& b) {
  constexpr double kSamePlace = 1e-6;
  const Vec3d across = a.direction * Dot(a.direction, b.point - a.point);
  const auto is_on = [](const Vec3d& point, const Feature& face) {
    const std::array<Facet, 1> place = {{{point, point, point}}};
    const auto nearest = NearestOf(place, face.surface);
    return nearest && nearest->Distance() <= kSamePlace + 1e-6 * Length(point);
  };
  if (is_on(b.point - across, a)) {
    return NearestPoints{b.point - across, b.point};
  }
  if (is_on(a.point + across, b)) {
    return NearestPoints{a.point, a.point + across};
  }
  return std::nullopt;
}

enum class Shape { kNone, kLine, kPlane };

Shape ShapeOf(const Feature& feature) {
  switch (feature.kind) {
    case Feature::Kind::kEdge:
    case Feature::Kind::kRound:
      return Shape::kLine;
    case Feature::Kind::kFace:
    // The axis of a circle is square to it, so it is like a face.
    case Feature::Kind::kCircle:
      return Shape::kPlane;
    case Feature::Kind::kPoint:
    case Feature::Kind::kCorner:
      break;
  }
  return Shape::kNone;
}

std::optional<double> AngleOf(const Feature& a, const Feature& b) {
  const Shape a_shape = ShapeOf(a);
  const Shape b_shape = ShapeOf(b);
  if (a_shape == Shape::kNone || b_shape == Shape::kNone) {
    return std::nullopt;
  }
  const double angle = AngleBetween(a.direction, b.direction);
  if (a_shape != b_shape) {
    return 90 - angle;
  }
  if (a.kind == Feature::Kind::kFace && b.kind == Feature::Kind::kFace &&
      angle > kParallelDegrees && Dot(a.direction, b.direction) > 0) {
    // They face about the same way, so the angle between them is wider than a right one.
    return 180 - angle;
  }
  return angle;
}

}  // namespace

Amounts MeasureAmounts(const Scene& scene, const Selection& selection) {
  Amounts result;
  for (const InstanceId& id : selection) {
    ForEachPart(scene, id, [&result](const Part& part, const Matrix4& world) {
      if (part.role == PartRole::kNegative) {
        result.has_negative_parts = true;
      }
      if (part.role != PartRole::kNormal) {
        return;
      }
      // From the middle, since numbers get less exact far away.
      const Vec3d middle = part.mesh->bounds().center();
      double volume = 0;
      for (const Triangle& triangle : part.mesh->triangles()) {
        const auto corner = [&](std::size_t i) {
          return world.TransformVector(ToDouble(part.mesh->vertices()[triangle.at(i)]) - middle);
        };
        const Vec3d a = corner(0);
        const Vec3d cross = Cross(corner(1) - a, corner(2) - a);
        result.area_mm2 += Length(cross) / 2;
        volume += Dot(a, cross) / 6;
      }
      // It is negative if the part is mirrored or inside out.
      result.volume_mm3 += std::abs(volume);
    });
  }
  return result;
}

std::optional<Measurement> MeasureBetween(const Scene& scene, const MeasuredThing& first,
                                          const MeasuredThing& second,
                                          const std::function<bool()>& should_stop) {
  Measurement result;
  if (!first.object && !second.object) {
    const Feature& a = first.feature;
    const Feature& b = second.feature;
    result.angle_degrees = AngleOf(a, b);
    if (a.kind == Feature::Kind::kFace && b.kind == Feature::Kind::kFace &&
        result.angle_degrees.value_or(90) <= kParallelDegrees) {
      result.between_planes_mm = std::abs(Dot(a.direction, b.point - a.point));
    }
    std::optional<NearestPoints> points;
    if (IsAxis(a)) {
      points = NearestToAxis(a, b);
    } else if (IsAxis(b)) {
      points = NearestToAxis(b, a);
      if (points) {
        std::swap(points->on_first, points->on_second);
      }
    }
    if (points) {
      result.nearest = *points;
      return result;
    }
  }
  if (result.between_planes_mm) {
    if (const auto points = SquareToFaces(first.feature, second.feature)) {
      result.nearest = *points;
      return result;
    }
  }
  const auto places = [&scene](const MeasuredThing& thing) {
    return thing.object ? SurfaceOf(scene, *thing.object) : PlacesOf(thing.feature);
  };
  const auto nearest = NearestOf(places(first), places(second), should_stop);
  if (!nearest) {
    return std::nullopt;
  }
  result.nearest = *nearest;
  return result;
}

}  // namespace mulciber
