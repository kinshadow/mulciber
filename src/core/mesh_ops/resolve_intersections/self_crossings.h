#ifndef MULCIBER_CORE_MESH_OPS_RESOLVE_INTERSECTIONS_SELF_CROSSINGS_H_
#define MULCIBER_CORE_MESH_OPS_RESOLVE_INTERSECTIONS_SELF_CROSSINGS_H_

#include <cstdint>
#include <optional>
#include <span>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"
#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// What is left of a surface that passed through itself.
struct OuterSurface {
  explicit OuterSurface(MemoryBudget& budget)
      : new_vertices(budget), triangles(budget), sources(budget) {}

  BudgetVector<Vec3f> new_vertices;  // Their numbers follow those of the mesh.
  BudgetVector<Triangle> triangles;
  BudgetVector<TriangleSource> sources;
};

// Cuts a closed surface along the lines where it passes through itself, and keeps what has the
// outside in front of it and the inside behind it. `surface` has the numbers of its triangles in
// the mesh. If `is_inside_out`, they face inward, and so does the result.
//
// Nothing if it can't be done. Works on all processor cores.
[[nodiscard]] std::optional<OuterSurface> KeepOutside(const Mesh& mesh,
                                                      std::span<const std::uint32_t> surface,
                                                      bool is_inside_out,
                                                      OperationContext& context);

[[nodiscard]] std::uint64_t EstimateKeepOutsideBytes(std::size_t triangle_count);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_RESOLVE_INTERSECTIONS_SELF_CROSSINGS_H_
