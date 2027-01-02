#ifndef MULCIBER_CORE_GEOMETRY_ROUND_EDGES_H_
#define MULCIBER_CORE_GEOMETRY_ROUND_EDGES_H_

#include <cstdint>
#include <span>
#include <variant>
#include <vector>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/geometry/sharp_edges.h"
#include "core/geometry/solids.h"
#include "core/geometry/triangle_source.h"

namespace mulciber {

// Rounds or bevels chosen edges of a solid (DT13).

struct EdgeShape {
  bool is_bevel = false;
  // The radius, or how far a bevel goes along both surfaces, in millimeters in the world.
  double size_mm = 2;
};

struct RoundedEdges {
  MeshPtr mesh;  // Where the old one was, and not in the world.
  std::vector<TriangleSource> sources;
};

struct RoundEdgesError {
  enum class Kind {
    kTooLarge,  // There is too little room beside some edges, or they bend too tightly.
    kTooSharp,  // The surface nearly turns back at some edges.
    kFailed,
    kCanceled,
  };
  Kind kind = Kind::kFailed;
  std::vector<std::uint32_t> edges = {};  // Which ones.
};

// `chosen` has numbers of `edges.edges()`. Outer edges lose material, and inner ones get some.
// Edges that go on without a corner become one, and a corner becomes part of a ball if all of its
// edges are rounded. May take long. Throws std::bad_alloc.
[[nodiscard]] std::variant<RoundedEdges, RoundEdgesError> RoundEdges(
    const SharpEdges& edges, std::span<const std::uint32_t> chosen, const EdgeShape& shape,
    MemoryBudget& memory, SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_ROUND_EDGES_H_
