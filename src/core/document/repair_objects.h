#ifndef MULCIBER_CORE_DOCUMENT_REPAIR_OBJECTS_H_
#define MULCIBER_CORE_DOCUMENT_REPAIR_OBJECTS_H_

#include <cstddef>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "core/document/document.h"
#include "core/mesh_ops/runner/repair.h"

namespace mulciber {

// Repairing meshes of a scene, with their colors and painting.

struct ObjectRepairRequest {
  std::vector<ObjectId> objects;  // All of their parts, in all of their copies.
  std::shared_ptr<const RepairScript> script = nullptr;  // Lengths are those of the objects.
  // For one hole: its mesh and its outline. Everything else then stays.
  MeshPtr only_mesh = nullptr;
  std::vector<Vec3f> outline = {};
};

struct ObjectRepair {
  Scene scene;
  // For each mesh that was changed, by the one before.
  std::map<MeshPtr, RepairOutcome> outcomes;
  bool was_stopped = false;  // By RepairProgress::StopHere().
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

// The length that the first step of the script really uses for its setting `id`. The largest one if
// it isn't the same for all objects. 0 if there is none.
[[nodiscard]] double UsedLength(const Scene& scene, const ObjectRepairRequest& request,
                                std::string_view id);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_REPAIR_OBJECTS_H_
