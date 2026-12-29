#ifndef MULCIBER_CORE_DOCUMENT_EXTRUDE_OBJECTS_H_
#define MULCIBER_CORE_DOCUMENT_EXTRUDE_OBJECTS_H_

#include <variant>

#include "core/document/changed_objects.h"
#include "core/document/document.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Straight sides from a height down to the plate, for whole objects (ME6).

struct ExtrudeRequest {
  // The height counts for the first of the copies of each object. The others change with it.
  Selection copies;
  double height_mm = 0;  // In the world.
  double ground_mm = 0;  // The height of the plate.
};

// What is printed and holes change, and modifiers and support blockers stay. Colors stay on what is
// above. May take long, and can be called from any thread.
[[nodiscard]] std::variant<ChangedObjects, ObjectChangeError> ExtrudeObjectsDown(
    const Scene& scene, const ExtrudeRequest& request, SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_EXTRUDE_OBJECTS_H_
