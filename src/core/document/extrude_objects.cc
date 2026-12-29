#include "core/document/extrude_objects.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <exception>
#include <new>
#include <optional>
#include <utility>
#include <vector>

#include "core/document/carried_surface.h"
#include "core/geometry/extrude_down.h"

namespace mulciber {
namespace {

ObjectChangeError ErrorFor(const SolidError& error) {
  switch (error.kind) {
    case SolidError::Kind::kNotSolid:
      return ObjectChangeError::kNotSolid;
    case SolidError::Kind::kCanceled:
      return ObjectChangeError::kCanceled;
    default:
      return ObjectChangeError::kFailed;
  }
}

Part WithMesh(const Part& old, SolidMesh made, const Matrix4& world, SolidProgress& progress) {
  Part result = old;
  result.mesh = std::move(made.mesh);
  result.ForgetSettings();
  const std::array sources = {
      SurfaceSource{.part = &old, .transform = {}, .filament = {}, .has_attributes = true}};
  CarrySurface(result, made.origins, sources, FinestPaint(world),
               [&progress] { return progress.is_canceled(); });
  return result;
}

}  // namespace

std::variant<ChangedObjects, ObjectChangeError> ExtrudeObjectsDown(const Scene& scene,
                                                                   const ExtrudeRequest& request,
                                                                   SolidProgress& progress) {
  try {
    ChangedObjects result;
    result.scene = scene;
    const auto first_copy = [&request](const Object& object) -> std::optional<std::size_t> {
      const auto copy = request.copies.lower_bound({object.id, 0});
      return copy != request.copies.end() && copy->object == object.id &&
                     copy->index < object.instances.size()
                 ? std::optional(copy->index)
                 : std::nullopt;
    };
    std::size_t part_count = 0;
    for (const Object& object : scene.objects) {
      part_count += first_copy(object) ? object.parts.size() : 0;
    }
    std::size_t step = 0;
    for (Object& object : result.scene.objects) {
      const std::optional<std::size_t> copy = first_copy(object);
      if (!copy) {
        continue;
      }
      const Matrix4 to_world = scene.WorldTransform(object.instances[*copy]);
      std::vector<Part> parts;
      for (const Part& part : object.parts) {
        progress.StartStep(step++, part_count);
        if (part.role != PartRole::kNormal && part.role != PartRole::kNegative) {
          parts.push_back(part);
          continue;
        }
        const Matrix4 world = to_world * part.transform;
        auto made = ExtrudeDown(part.mesh, world, request.height_mm, request.ground_mm, progress);
        if (const auto* error = std::get_if<SolidError>(&made)) {
          return ErrorFor(*error);
        }
        auto& extruded = std::get<ExtrudedDown>(made);
        if (extruded.kind == ExtrudedDown::Kind::kSame) {
          parts.push_back(part);
          continue;
        }
        result.is_changed = true;
        if (extruded.kind == ExtrudedDown::Kind::kChanged) {
          parts.push_back(WithMesh(part, std::move(extruded.mesh), world, progress));
        }
      }
      if (std::ranges::find(parts, PartRole::kNormal, &Part::role) == parts.end()) {
        return ObjectChangeError::kNothingLeft;
      }
      object.parts = std::move(parts);
    }
    if (progress.is_canceled()) {
      return ObjectChangeError::kCanceled;
    }
    return result;
  } catch (const std::bad_alloc&) {
    return ObjectChangeError::kOutOfMemory;
  } catch (const std::exception&) {
    return ObjectChangeError::kFailed;
  }
}

}  // namespace mulciber
