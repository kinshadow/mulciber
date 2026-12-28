#include "core/document/part_edit.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <utility>

#include "core/document/arrange.h"

namespace mulciber {
namespace {

// Null if there is no such copy.
template <typename SceneType>
auto* FindObject(SceneType& scene, const InstanceId& copy) {
  const auto found = std::ranges::find(scene.objects, copy.object, &Object::id);
  return found != scene.objects.end() && copy.index < found->instances.size() ? &*found : nullptr;
}

bool IsPrinted(const Part& part) { return part.role == PartRole::kNormal; }

}  // namespace

bool CanEditParts(const Object& object) {
  return std::ranges::none_of(object.instances, &Instance::is_locked);
}

std::optional<Scene> WithOnlyPart(const Scene& scene, const InstanceId& copy, std::size_t part) {
  Scene result = scene;
  Object* const object = FindObject(result, copy);
  if (object == nullptr || part >= object->parts.size()) {
    return std::nullopt;
  }
  object->parts = {Part(object->parts[part])};
  return result;
}

std::optional<Scene> WithPartArranged(const Scene& scene, const InstanceId& copy, std::size_t part,
                                      const Scene& arranged) {
  Scene result = scene;
  Object* const object = FindObject(result, copy);
  const Object* const changed = FindObject(arranged, copy);
  if (object == nullptr || changed == nullptr || part >= object->parts.size()) {
    return std::nullopt;
  }
  const Matrix4& before = object->instances[copy.index].transform;
  const Matrix4& after = changed->instances[copy.index].transform;
  const std::optional<Matrix4> inverse = before.Inverse();
  if (!inverse) {
    return std::nullopt;
  }
  if (after != before) {
    object->parts[part].transform = *inverse * after * object->parts[part].transform;
  }
  return result;
}

std::optional<Scene> WithPartAdded(const Scene& scene, const InstanceId& copy, Part part,
                                   const Matrix4& world) {
  Scene result = scene;
  Object* const object = FindObject(result, copy);
  if (object == nullptr) {
    return std::nullopt;
  }
  const Matrix4 object_to_world = scene.WorldTransform(object->instances[copy.index]);
  const std::optional<Matrix4> inverse = object_to_world.Inverse();
  if (!inverse) {
    return std::nullopt;
  }
  const double width = part.mesh->BoundsAfter(world).size().x;
  const double tolerance = width / 1000;
  const Vec3d corner = world.TransformPoint({});
  double distance = 0;
  const auto is_taken = [&](const Part& other) {
    const Vec3d there = (object_to_world * other.transform).TransformPoint({});
    return other.mesh == part.mesh && other.role == part.role &&
           Length(there - corner - Vec3d{distance, 0, 0}) < tolerance;
  };
  while (std::ranges::any_of(object->parts, is_taken)) {
    distance += width;
  }
  part.transform = *inverse * Matrix4::Translation({distance, 0, 0}) * world;
  object->parts.push_back(std::move(part));
  return result;
}

Scene WithoutPart(const Scene& scene, ObjectId object, std::size_t part) {
  Scene result = scene;
  const auto found = std::ranges::find(result.objects, object, &Object::id);
  if (found == result.objects.end() || part >= found->parts.size()) {
    return result;
  }
  found->parts.erase(found->parts.begin() + static_cast<std::ptrdiff_t>(part));
  if (std::ranges::none_of(found->parts, IsPrinted)) {
    result.objects.erase(found);
  }
  return result;
}

std::optional<AddedHole> WithHole(const Scene& scene, const InstanceId& copy, PrimitiveShape shape,
                                  std::string name, const std::optional<Matrix4>& plane) {
  constexpr double kMarginMm = 1;
  const std::optional<Bounds> bounds = ExactBounds(scene, {copy});
  const Object* const object = FindObject(scene, copy);
  if (!bounds || object == nullptr) {
    return std::nullopt;
  }
  Primitive primitive = DefaultPrimitive(shape);
  const double default_width = std::max(primitive.size.x, primitive.size.y);
  double width = std::min(default_width, std::min(bounds->size().x, bounds->size().y) / 2);
  if (width > 1) {
    width = std::floor(width);
  }
  const double factor = width / default_width;
  primitive.size = primitive.size * factor;
  primitive.wall *= factor;
  Vec3d place = bounds->center();
  if (plane) {
    // Half of it goes in.
    place = {0, 0, -primitive.size.z / 2};
  } else if (shape == PrimitiveShape::kBox || shape == PrimitiveShape::kCylinder ||
             shape == PrimitiveShape::kPrism) {
    // Beyond both sides, so that no thin skin is left there.
    primitive.size.z = bounds->size().z + 2 * kMarginMm;
    place.z = bounds->minimum.z - kMarginMm;
  } else {
    place.z = bounds->maximum.z - primitive.size.z / 2;
  }
  primitive = Corrected(primitive);
  Part part;
  part.name = std::move(name);
  part.role = PartRole::kNegative;
  part.mesh = MakePrimitive(primitive);
  part.primitive = primitive;
  const std::size_t number = object->parts.size();
  auto result = WithPartAdded(scene, copy, std::move(part),
                              plane.value_or(Matrix4()) * Matrix4::Translation(place));
  return result ? std::optional(AddedHole{*std::move(result), number}) : std::nullopt;
}

bool HasHoles(const Object& object) {
  return std::ranges::find(object.parts, PartRole::kNegative, &Part::role) != object.parts.end();
}

}  // namespace mulciber
