#ifndef MULCIBER_CORE_DOCUMENT_THICKEN_OBJECTS_H_
#define MULCIBER_CORE_DOCUMENT_THICKEN_OBJECTS_H_

#include <array>
#include <variant>
#include <vector>

#include "core/document/changed_objects.h"
#include "core/document/document.h"
#include "core/document/mesh_change.h"
#include "core/geometry/memory_budget.h"
#include "core/geometry/open_shells.h"
#include "core/geometry/solids.h"
#include "core/geometry/surface_finder.h"

namespace mulciber {

// A thickness for the open surfaces of whole objects (AR20).

struct ThickenObjectsRequest {
  // In all of their copies. Only parts that are printed change. Holes and modifiers stay.
  std::vector<ObjectId> objects;
  // In the world, as the first copy of each object is.
  ThickenRequest how;
  // The height of the plate. Copies that stand on it still do afterwards.
  double ground_mm = 0;
};

// The numbers of ChangedObjects are for all parts together.
struct ThickenedObjects : ChangedObjects {
  // Where there is less room or none, in the first copy. If it can't be done for one of the parts,
  // nothing is changed, and these are the places in all such parts.
  std::vector<Facet> marked;
  std::vector<std::array<Vec3d, 2>> marked_border;  // The lines around these.
  bool is_refused = false;
  // For showing where it goes: for each part with open surfaces, in the first copy.
  std::vector<HollowSide> sides;
};

// May take long, and can be called from any thread. What is closed already stays as it is.
[[nodiscard]] std::variant<ThickenedObjects, ObjectChangeError> ThickenObjects(
    const Scene& scene, const ThickenObjectsRequest& request, SolidProgress& progress,
    MemoryBudget& memory);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_THICKEN_OBJECTS_H_
