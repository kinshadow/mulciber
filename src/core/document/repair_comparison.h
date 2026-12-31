#ifndef MULCIBER_CORE_DOCUMENT_REPAIR_COMPARISON_H_
#define MULCIBER_CORE_DOCUMENT_REPAIR_COMPARISON_H_

#include <array>
#include <functional>
#include <map>
#include <memory>
#include <optional>

#include "core/document/document.h"
#include "core/geometry/vector.h"
#include "core/mesh_ops/runner/repair.h"

namespace mulciber {

// The original and the result of a repair together (AR12).
struct RepairComparison {
  double largest_mm = 0;  // How far the surface is from where it was, at most, in the world.
  std::optional<std::array<Vec3d, 2>> place;  // Where that is. Nothing if nothing moved.
  ScenePtr scene;  // The result, and what is gone from the original as see-through parts.
};

// `repaired` is the scene with the meshes of the outcomes, which are by the meshes before. May
// take seconds, and can be called from any thread. Null if `should_stop` says so, or if there is
// not enough memory.
[[nodiscard]] std::shared_ptr<const RepairComparison> CompareRepair(
    const Scene& repaired, const std::map<MeshPtr, RepairOutcome>& outcomes,
    const std::function<bool()>& should_stop);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_REPAIR_COMPARISON_H_
