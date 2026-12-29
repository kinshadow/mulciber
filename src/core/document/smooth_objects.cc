#include "core/document/smooth_objects.h"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <map>
#include <memory>
#include <new>
#include <utility>

#include "core/document/object_operation.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

// Colors and painting belong to the triangles, which are the same.
void Replace(Part& part, const MeshPtr& mesh) {
  if (part.file_data && part.file_data->mesh == part.mesh) {
    PartFileData data = *part.file_data;
    data.mesh = mesh;
    data.is_piece = true;  // No longer the shape in the file.
    part.file_data = std::make_shared<const PartFileData>(std::move(data));
  }
  part.mesh = mesh;
  part.ForgetSettings();
}

struct Smoothed {
  MeshPtr mesh;  // Null if nothing changed.
  double moved = 0;
};

}  // namespace

std::variant<ChangedObjects, ObjectChangeError> SmoothObjects(const Scene& scene,
                                                              const SmoothRequest& request,
                                                              SolidProgress& progress,
                                                              MemoryBudget& memory) {
  const MeshOperation* const operation = FindOperation("smooth");
  if (operation == nullptr) {
    return ObjectChangeError::kNotInThisBuild;
  }
  try {
    ChangedObjects result;
    result.scene = scene;
    std::size_t part_count = 0;
    for (const Object& object : scene.objects) {
      part_count += IsChosen(object, request.objects) ? object.parts.size() : 0;
    }
    // Parts that shared a mesh still do.
    std::map<MeshPtr, Smoothed> known;
    std::size_t step = 0;
    for (Object& object : result.scene.objects) {
      if (!IsChosen(object, request.objects)) {
        continue;
      }
      for (Part& part : object.parts) {
        progress.StartStep(step++, part_count);
        if (part.role != PartRole::kNormal) {
          continue;
        }
        auto found = known.find(part.mesh);
        if (found == known.end()) {
          ObjectOperationContext context(memory, progress);
          auto run = operation->Run(*part.mesh, {}, {{"strength", request.strength}}, context);
          if (const auto* error = std::get_if<OperationError>(&run)) {
            return ErrorFor(*error);
          }
          const auto& done = std::get<OperationResult>(run);
          found = known.emplace(part.mesh, Smoothed{done.mesh, done.largest_move_mm}).first;
        }
        if (const Smoothed& smoothed = found->second; smoothed.mesh) {
          result.is_changed = true;
          result.change_mm =
              std::max(result.change_mm, smoothed.moved * LargestScale(object, part));
          Replace(part, smoothed.mesh);
        }
      }
      KeepOnGround(scene, request.ground_mm, object);
    }
    return result;
  } catch (const std::bad_alloc&) {
    return ObjectChangeError::kOutOfMemory;
  } catch (const std::exception&) {
    return ObjectChangeError::kFailed;
  }
}

}  // namespace mulciber
