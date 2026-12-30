#ifndef MULCIBER_CORE_DOCUMENT_SIMPLIFY_OBJECTS_H_
#define MULCIBER_CORE_DOCUMENT_SIMPLIFY_OBJECTS_H_

#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>
#include <vector>

#include "core/document/changed_objects.h"
#include "core/document/document.h"
#include "core/geometry/memory_budget.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Fewer triangles for whole objects, with their colors and painting (ME1).

struct SimplifyRequest {
  std::vector<ObjectId> objects;  // All of their parts, in all of their copies.
  // The surface moves by no more than this, in the world.
  std::optional<double> most_mm = {};
  // Ends when there are this few in all parts together. Each gets its share.
  std::optional<std::size_t> triangles = {};
  // The height of the plate. Copies that stand on it still do afterwards.
  double ground_mm = 0;
};

struct SimplifiedObjects : ChangedObjects {
  // Over all parts, but for only one copy of each object.
  std::size_t before = 0;
  std::size_t after = 0;
  // Triangles that stay because the line between two colors goes along them.
  std::size_t kept_for_colors = 0;
};

// May take long, and can be called from any thread. What is solid stays solid. Without anything to
// take out, the scene is the same.
[[nodiscard]] std::variant<SimplifiedObjects, ObjectChangeError> SimplifyObjects(
    const Scene& scene, const SimplifyRequest& request, SolidProgress& progress,
    MemoryBudget& memory);

// Those of these triangles that can be simplified. The others have a corner on a line between two
// colors, which would get teeth.
[[nodiscard]] std::vector<std::uint32_t> WithoutColorBorders(const Part& part,
                                                             std::vector<std::uint32_t> triangles);

// How many triangles these objects have, counted in the same way.
[[nodiscard]] std::size_t CountTriangles(const Scene& scene, const std::vector<ObjectId>& objects);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_SIMPLIFY_OBJECTS_H_
