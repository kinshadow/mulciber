#ifndef MULCIBER_CORE_DOCUMENT_OFFSET_OBJECTS_H_
#define MULCIBER_CORE_DOCUMENT_OFFSET_OBJECTS_H_

#include <variant>
#include <vector>

#include "core/document/changed_objects.h"
#include "core/document/document.h"
#include "core/geometry/memory_budget.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Objects that are larger or smaller by an exact distance, so that they fit into others (DT14).

struct OffsetObjectsRequest {
  // In all of their copies. Each part that is printed changes by itself. Modifiers stay.
  std::vector<ObjectId> objects;
  double distance_mm = 0;  // In the world, in the first copy of each. Above 0, they grow.
  // The height of the plate. Copies that stand on it still do afterwards.
  double ground_mm = 0;
};

struct OffsetObjectsResult : ChangedObjects {
  // Holes were cut first. By itself, a hole would get shorter too, and no longer go through.
  bool has_cut_holes = false;
  double most_off_mm = 0;  // As in OffsetSurface, and so is this:
  double short_area_mm2 = 0;
};

// May take long, and can be called from any thread.
[[nodiscard]] std::variant<OffsetObjectsResult, ObjectChangeError> OffsetObjects(
    const Scene& scene, const OffsetObjectsRequest& request, SolidProgress& progress,
    MemoryBudget& memory);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_OFFSET_OBJECTS_H_
