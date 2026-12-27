#ifndef MULCIBER_CORE_DOCUMENT_REPAIR_OBJECTS_H_
#define MULCIBER_CORE_DOCUMENT_REPAIR_OBJECTS_H_

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/mesh_ops/runner/repair.h"

namespace mulciber {

// Repairing meshes of a scene, with their colors and painting.

struct ObjectRepairRequest {
  std::vector<ObjectId> objects;  // All of their parts, in all of their copies.
  const RepairScript* script = nullptr;
  // For one hole: its mesh and its outline. Everything else then stays.
  MeshPtr only_mesh = nullptr;
  std::vector<Vec3f> outline = {};
};

struct ObjectRepair {
  Scene scene;
  // For each mesh that was changed, by the one before.
  std::map<MeshPtr, RepairOutcome> outcomes;
  // Painting that divides triangles can't follow them when they change.
  std::size_t lost_painting = 0;
};

struct ObjectRepairError {
  RepairError error;
  std::optional<ObjectId> object = {};  // The one that was being repaired.
};

// May take long, and can be called from any thread. Meshes without faults are not touched.
[[nodiscard]] std::variant<ObjectRepair, ObjectRepairError> RepairObjects(
    const Scene& scene, const ObjectRepairRequest& request, RepairProgress& progress,
    MemoryBudget& memory);

// About the most memory that it needs at one time.
[[nodiscard]] std::uint64_t EstimateMemory(const Scene& scene, const ObjectRepairRequest& request);

// What the colors of `old_mesh` become on `mesh`. Null if there are none left. Adds to
// `lost_painting` how many triangles lose theirs.
[[nodiscard]] SurfaceColorsPtr CarriedColors(const SurfaceColors& colors, const Mesh& old_mesh,
                                             const Mesh& mesh,
                                             const std::vector<TriangleSource>& sources,
                                             std::size_t& lost_painting);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_REPAIR_OBJECTS_H_
