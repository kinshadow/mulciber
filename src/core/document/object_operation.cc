#include "core/document/object_operation.h"

#include <array>
#include <cmath>
#include <cstddef>

#include "core/document/arrange.h"
#include "core/document/carried_surface.h"

namespace mulciber {

ObjectChangeError ErrorFor(const OperationError& error) {
  switch (error.kind) {
    case OperationError::Kind::kCanceled:
      return ObjectChangeError::kCanceled;
    case OperationError::Kind::kOutOfMemory:
      return ObjectChangeError::kOutOfMemory;
    default:
      return ObjectChangeError::kFailed;
  }
}

bool IsChosen(const Object& object, const std::vector<ObjectId>& objects) {
  return std::ranges::find(objects, object.id) != objects.end();
}

double LargestScale(const Object& object, const Part& part) {
  double result = 0;
  for (const Instance& copy : object.instances) {
    const Matrix4 to_world = copy.transform * part.transform;
    double sum = 0;
    double longest = 0;
    for (const Vec3d& axis : {Vec3d{1, 0, 0}, Vec3d{0, 1, 0}, Vec3d{0, 0, 1}}) {
      const Vec3d way = to_world.TransformVector(axis);
      sum += Dot(way, way);
      longest = std::max(longest, Length(way));
    }
    // Exact without skewing. With it, the root of the sum is never too low.
    const Vec3d x = to_world.TransformVector({1, 0, 0});
    const Vec3d y = to_world.TransformVector({0, 1, 0});
    const Vec3d z = to_world.TransformVector({0, 0, 1});
    const double skew = std::abs(Dot(x, y)) + std::abs(Dot(y, z)) + std::abs(Dot(z, x));
    result = std::max(result, skew <= 1e-9 * sum ? longest : std::sqrt(sum));
  }
  return result;
}

void KeepOnGround(const Scene& before, double ground_mm, Object& object) {
  const auto old = std::ranges::find(before.objects, object.id, &Object::id);
  for (std::size_t i = 0; i < object.instances.size(); ++i) {
    Instance& copy = object.instances[i];
    const Matrix4 to_world = before.WorldTransform(copy);
    constexpr double kTouchingMm = 0.01;
    const double lowest = ExactBounds(*old, to_world).minimum.z;
    const double raised = ExactBounds(object, to_world).minimum.z - lowest;
    if (std::abs(lowest - ground_mm) <= kTouchingMm && raised != 0) {
      copy.transform = Matrix4::Translation({0, 0, -raised}) * copy.transform;
    }
  }
}

void CarryOver(Part& part, const Part& before, std::span<const TriangleSource> sources) {
  std::vector<SolidTriangle> origins;
  origins.reserve(sources.size());
  std::vector<std::uint8_t> keeps_corners;
  keeps_corners.reserve(sources.size());
  for (const TriangleSource& source : sources) {
    const bool is_new = source.triangle == TriangleSource::kNew;
    origins.push_back(is_new ? SolidTriangle{1, 0} : SolidTriangle{0, source.triangle});
    keeps_corners.push_back(!is_new && !source.is_changed ? 1 : 0);
  }
  const std::array<SurfaceSource, 1> from = {
      SurfaceSource{.part = &before, .transform = {}, .filament = {}, .has_attributes = true}};
  CarrySurface(part, origins, from, FinestPaint(part.transform), {}, keeps_corners);
}

}  // namespace mulciber
