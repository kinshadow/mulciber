#include "core/document/work_plane.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <utility>

#include "core/document/arrange.h"

namespace mulciber {

Matrix4 WorkPlane::Frame() const {
  return start * Matrix4::Translation({0, 0, height_mm}) *
         RotationAround(Axis::kZ, turn_degrees, {}) * RotationAround(Axis::kX, lean_x_degrees, {}) *
         RotationAround(Axis::kY, lean_y_degrees, {});
}

Matrix4 FrameOnFace(const Vec3d& point, const Vec3d& normal) {
  constexpr double kFlat = 1e-6;
  const Vec3d level = Cross({0, 0, 1}, normal);
  const Vec3d x = Length(level) > kFlat ? Normalized(level) : Vec3d{1, 0, 0};
  const Vec3d y = Normalized(Cross(normal, x));
  const std::array<Vec3d, 4> columns = {x, y, Cross(x, y), point};
  Matrix4 result;
  for (std::size_t i = 0; i < columns.size(); ++i) {
    result.at(0, i) = columns.at(i).x;
    result.at(1, i) = columns.at(i).y;
    result.at(2, i) = columns.at(i).z;
  }
  return result;
}

Instance PlaceOnPlane(const Scene& scene, const Bounds& bounds, const Matrix4& plane) {
  constexpr double kTouching = 0.01;
  const Matrix4 to_plane = plane.Inverse().value_or(Matrix4());
  // Only what stands on the plane or floats above it is in the way, not what the plane goes
  // through, such as the walls around a pocket.
  Scene standing;
  standing.bed = scene.bed;
  for (const Object& object : scene.objects) {
    for (const Instance& instance : object.instances) {
      const Matrix4 there = to_plane * scene.WorldTransform(instance);
      if (ExactBounds(object, there).minimum.z > -kTouching) {
        Object& other = standing.objects.emplace_back(object);
        other.instances = {{0, there}};
      }
    }
  }
  const Matrix4 on_plane =
      FreePlace(standing, bounds, {}, {.stays_on_plate = false, .ground_mm = 0}).transform;
  const Matrix4 world = plane * on_plane;
  const std::size_t plate = NearestPlate(scene, world.TransformPoint(bounds.center()));
  return {plate, Matrix4::Translation(scene.PlateOrigin(plate) * -1) * world};
}

}  // namespace mulciber
