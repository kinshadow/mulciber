#ifndef MULCIBER_CORE_MESH_OPS_RUNNER_REPAIR_CHANGE_H_
#define MULCIBER_CORE_MESH_OPS_RUNNER_REPAIR_CHANGE_H_

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <vector>

#include "core/mesh_ops/runner/repair.h"

namespace mulciber {

// How a repair changed the shape (AR12). Walls that were removed from the inside don't count.
struct RepairChange {
  // The farthest that any place of one surface is from the other, whichever is farther.
  double largest_mm = 0;
  // That place, and what is nearest to it on the other surface.
  std::array<Vec3d, 2> place = {};
  // Triangles of the original that are no longer there, or not where they were.
  std::vector<std::uint32_t> gone;
};

// May take seconds, and can be called from any thread. Nothing if `should_stop` says so.
[[nodiscard]] std::optional<RepairChange> MeasureChange(const Mesh& before,
                                                        const RepairOutcome& outcome,
                                                        const std::function<bool()>& should_stop);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_RUNNER_REPAIR_CHANGE_H_
