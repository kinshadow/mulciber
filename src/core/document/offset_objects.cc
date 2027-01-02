#include "core/document/offset_objects.h"

#include <algorithm>
#include <cstddef>
#include <exception>
#include <memory>
#include <new>
#include <utility>

#include "core/document/combine.h"
#include "core/document/object_operation.h"
#include "core/geometry/offset_surface.h"

namespace mulciber {
namespace {

ObjectChangeError ErrorFor(OffsetError error) {
  switch (error) {
    case OffsetError::kNotSolid:
      return ObjectChangeError::kNotSolid;
    case OffsetError::kNothingLeft:
      return ObjectChangeError::kNothingLeft;
    case OffsetError::kCanceled:
      return ObjectChangeError::kCanceled;
    default:
      return ObjectChangeError::kFailed;
  }
}

ObjectChangeError ErrorFor(const CombineError& error) {
  switch (error.kind) {
    case CombineError::Kind::kNotSolid:
      return ObjectChangeError::kNotSolid;
    case CombineError::Kind::kNothingLeft:
      return ObjectChangeError::kNothingLeft;
    case CombineError::Kind::kCanceled:
      return ObjectChangeError::kCanceled;
    default:
      return ObjectChangeError::kFailed;
  }
}

void Replace(Part& part, const OffsetSurface& done) {
  if (!done.sources.empty()) {
    const Part before = part;
    part.mesh = done.mesh;
    part.ForgetSettings();
    CarryOver(part, before, done.sources);
    return;
  }
  // Colors and painting belong to the triangles, which are the same.
  if (part.file_data && part.file_data->mesh == part.mesh) {
    PartFileData data = *part.file_data;
    data.mesh = done.mesh;
    data.is_piece = true;  // No longer the shape in the file.
    part.file_data = std::make_shared<const PartFileData>(std::move(data));
  }
  part.mesh = done.mesh;
  part.ForgetSettings();
}

bool IsPainted(const Part& part) {
  return part.surface || (part.file_data && part.file_data->attributes);
}

// Parts that shared a mesh still do, unless they are turned or have another size.
struct Known {
  MeshPtr mesh;
  Matrix4 to_world;
  bool is_traced = false;
  OffsetSurface done;
};

}  // namespace

std::variant<OffsetObjectsResult, ObjectChangeError> OffsetObjects(
    const Scene& scene, const OffsetObjectsRequest& request, SolidProgress& progress,
    MemoryBudget& memory) {
  try {
    OffsetObjectsResult result;
    result.scene = scene;
    CutHolesRequest holes;
    std::size_t part_count = 0;
    for (const Object& object : scene.objects) {
      if (!IsChosen(object, request.objects)) {
        continue;
      }
      part_count += object.parts.size();
      if (std::ranges::find(object.parts, PartRole::kNegative, &Part::role) != object.parts.end()) {
        holes.objects.push_back(object.id);
      }
    }
    if (request.distance_mm == 0) {
      return result;
    }
    if (!holes.objects.empty()) {
      auto cut = CutHoles(scene, holes, progress);
      if (auto* const done = std::get_if<CombineResult>(&cut)) {
        result.scene = std::move(done->scene);
        result.has_cut_holes = true;
      } else if (const auto& error = std::get<CombineError>(cut);
                 error.kind != CombineError::Kind::kNoContact) {
        return ErrorFor(error);
      }
    }
    std::vector<Known> known;
    std::size_t step = 0;
    for (Object& object : result.scene.objects) {
      if (!IsChosen(object, request.objects) || object.instances.empty()) {
        continue;
      }
      for (Part& part : object.parts) {
        progress.StartStep(step++, part_count);
        if (part.role != PartRole::kNormal) {
          continue;
        }
        Matrix4 to_world = scene.WorldTransform(object.instances.front()) * part.transform;
        // Where it is doesn't matter, and small numbers are more exact.
        for (const std::size_t row : {0U, 1U, 2U}) {
          to_world.at(row, 3) = 0;
        }
        const bool is_traced = IsPainted(part);
        auto found = std::ranges::find_if(known, [&](const Known& entry) {
          return entry.mesh == part.mesh && entry.to_world == to_world &&
                 entry.is_traced == is_traced;
        });
        if (found == known.end()) {
          auto run = MakeOffsetSurface(*part.mesh, to_world, request.distance_mm, memory, progress,
                                       is_traced);
          if (const auto* error = std::get_if<OffsetError>(&run)) {
            return ErrorFor(*error);
          }
          known.push_back(
              {part.mesh, to_world, is_traced, std::get<OffsetSurface>(std::move(run))});
          found = known.end() - 1;
        }
        result.is_changed = true;
        result.most_off_mm = std::max(result.most_off_mm, found->done.most_off_mm);
        result.short_area_mm2 += found->done.short_area_mm2;
        Replace(part, found->done);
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
