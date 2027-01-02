#ifndef MULCIBER_CORE_DOCUMENT_EDGE_ROUNDING_H_
#define MULCIBER_CORE_DOCUMENT_EDGE_ROUNDING_H_

#include <cstddef>
#include <cstdint>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/memory_budget.h"
#include "core/geometry/round_edges.h"
#include "core/geometry/sharp_edges.h"
#include "core/geometry/solids.h"

namespace mulciber {

struct EdgeRoundingRequest {
  ObjectId object;
  std::size_t part = 0;
  std::vector<std::uint32_t> edges;  // Numbers in the SharpEdges of the part.
  EdgeShape shape;
};

// The scene with edges of a part rounded or beveled, in all copies of the object (DT13). Colors and
// painting stay on the old surfaces. `edges` are those of the mesh of the part. May take long, and
// can be called from any thread.
[[nodiscard]] std::variant<Scene, RoundEdgesError> WithEdgesRounded(
    const Scene& scene, const SharpEdges& edges, const EdgeRoundingRequest& request,
    MemoryBudget& memory, SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_EDGE_ROUNDING_H_
