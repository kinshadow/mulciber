#ifndef MULCIBER_CORE_DOCUMENT_SMOOTH_OBJECTS_H_
#define MULCIBER_CORE_DOCUMENT_SMOOTH_OBJECTS_H_

#include <variant>
#include <vector>

#include "core/document/changed_objects.h"
#include "core/document/document.h"
#include "core/geometry/memory_budget.h"
#include "core/geometry/solids.h"

namespace mulciber {

// A more even surface for whole objects (ME2). The triangles stay, with their colors and painting.

struct SmoothRequest {
  // In all of their copies. Only parts that are printed change. Holes and modifiers stay.
  std::vector<ObjectId> objects;
  double strength = 0.25;  // From 0 to 1.
  // The height of the plate. Copies that stand on it still do afterwards.
  double ground_mm = 0;
};

// May take long, and can be called from any thread. What is solid stays solid.
[[nodiscard]] std::variant<ChangedObjects, ObjectChangeError> SmoothObjects(
    const Scene& scene, const SmoothRequest& request, SolidProgress& progress,
    MemoryBudget& memory);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_SMOOTH_OBJECTS_H_
