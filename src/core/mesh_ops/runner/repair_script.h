#ifndef MULCIBER_CORE_MESH_OPS_RUNNER_REPAIR_SCRIPT_H_
#define MULCIBER_CORE_MESH_OPS_RUNNER_REPAIR_SCRIPT_H_

#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include "core/mesh_ops/api/mesh_operation.h"

namespace mulciber {

// Repairs are lists of mesh operations. See docs/mesh-editing.md, "Repair scripts".

struct RepairStep {
  std::string operation;  // The id.
  OperationSettings settings = {};
  int version = 0;  // Of the operation, when the user made this. 0 if it isn't known.

  friend bool operator==(const RepairStep&, const RepairStep&) = default;
};
using RepairScript = std::vector<RepairStep>;

inline constexpr std::size_t kMaximumRepairSteps = 100;

// Closes the surface, and hardly changes the shape.
[[nodiscard]] const RepairScript& SimpleRepair();
// Also separates what is joined wrongly, and merges shells that cross.
[[nodiscard]] const RepairScript& StandardRepair();
// Makes a new surface around everything, which loses fine detail.
[[nodiscard]] const RepairScript& RebuildRepair();

// By the names that the command line uses: "simple", "standard" and "rebuild". Null for others.
inline constexpr std::array<std::string_view, 3> kIncludedRepairs = {"simple", "standard",
                                                                     "rebuild"};
[[nodiscard]] const RepairScript* FindIncludedRepair(std::string_view name);

// Whether a script can have it. Those that need a selection would have nothing to work on.
[[nodiscard]] bool CanBeRepairStep(const OperationInfo& operation);

// With lengths for a mesh that is shown `scale` times as large. Only those that are in the script
// are changed, not the usual ones.
[[nodiscard]] RepairScript ForScale(RepairScript script, double scale);

}  // namespace mulciber

#endif  // MULCIBER_CORE_MESH_OPS_RUNNER_REPAIR_SCRIPT_H_
