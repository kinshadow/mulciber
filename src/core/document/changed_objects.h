#ifndef MULCIBER_CORE_DOCUMENT_CHANGED_OBJECTS_H_
#define MULCIBER_CORE_DOCUMENT_CHANGED_OBJECTS_H_

#include <cstddef>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/triangle_source.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// What comes out when a mesh operation changes whole objects.
struct ChangedObjects {
  Scene scene;
  bool is_changed = false;  // Otherwise the scene is the same.
  double change_mm = 0;     // The farthest that the surface moved, in the world.
  // For a single part: what the operation counts, such as holes that were filled.
  std::size_t fixed = 0;
  // For a single part: what has become of the selection, if the operation says so.
  MeshSelection selected = {};
  // For a single part: as in OperationResult.
  std::size_t short_of = 0;
  std::size_t cut_away = 0;
  // For a single part: where its triangles come from. Empty if it isn't known.
  std::vector<TriangleSource> sources = {};
};

enum class ObjectChangeError {
  kCanceled,
  kOutOfMemory,
  kNotInThisBuild,
  kNotSolid,
  kNothingLeft,  // Of one of the objects.
  kTooMany,      // More objects or parts would be made than anyone can use.
  kFailed,
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_CHANGED_OBJECTS_H_
