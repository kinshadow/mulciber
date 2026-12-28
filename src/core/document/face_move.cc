#include "core/document/face_move.h"

#include <algorithm>
#include <array>
#include <utility>

#include "core/document/carried_surface.h"

namespace mulciber {

std::variant<Scene, MoveFaceError> WithFaceMoved(const Scene& scene, const FaceMoveRequest& request,
                                                 SolidProgress& progress) {
  Scene result = scene;
  const auto object = std::ranges::find(result.objects, request.copy.object, &Object::id);
  if (object == result.objects.end() || request.copy.index >= object->instances.size() ||
      request.part >= object->parts.size()) {
    return MoveFaceError::kFailed;
  }
  const Part old = object->parts[request.part];
  const Matrix4 world = scene.WorldTransform(object->instances[request.copy.index]) * old.transform;
  auto moved = MoveFace(old.mesh, world, request.triangle, request.distance_mm, progress);
  if (const auto* error = std::get_if<MoveFaceError>(&moved)) {
    return *error;
  }
  auto& face = std::get<MovedFace>(moved);
  Part& part = object->parts[request.part];
  part.mesh = std::move(face.mesh.mesh);
  part.primitive.reset();
  if (!face.has_same_triangles) {
    Part plain;
    plain.mesh = old.mesh;
    plain.filament = old.filament;
    plain.color = old.color;
    const std::array sources = {
        SurfaceSource{.part = &old, .transform = {}, .filament = {}, .has_attributes = true},
        SurfaceSource{.part = &plain, .transform = {}, .filament = {}, .has_attributes = false}};
    part.surface = nullptr;
    CarrySurface(part, face.mesh.origins, sources, FinestPaint(world),
                 [&] { return progress.is_canceled(); });
  }
  if (progress.is_canceled()) {
    return MoveFaceError::kCanceled;
  }
  return result;
}

}  // namespace mulciber
