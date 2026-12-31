#include "core/document/repair_objects.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <utility>

#include "core/document/object_operation.h"

namespace mulciber {
namespace {

struct Target {
  MeshPtr mesh;
  ObjectId object{};
  double scale = 1;
};

// Each mesh once, though several parts may share it.
std::vector<Target> FindTargets(const Scene& scene, const ObjectRepairRequest& request) {
  std::vector<Target> result;
  for (const Object& object : scene.objects) {
    if (std::ranges::find(request.objects, object.id) == request.objects.end()) {
      continue;
    }
    for (const Part& part : object.parts) {
      if ((request.only_mesh == nullptr || part.mesh == request.only_mesh) &&
          std::ranges::find(result, part.mesh, &Target::mesh) == result.end()) {
        result.push_back({part.mesh, object.id, LargestScale(object, part)});
      }
    }
  }
  return result;
}

}  // namespace

std::variant<ObjectRepair, ObjectRepairError> RepairObjects(const Scene& scene,
                                                            const ObjectRepairRequest& request,
                                                            RepairProgress& progress,
                                                            MemoryBudget& memory) {
  const std::vector<Target> targets = FindTargets(scene, request);
  ObjectRepair result{.scene = scene, .outcomes = {}};
  for (std::size_t i = 0; i < targets.size(); ++i) {
    const RepairScript script = ForScale(*request.script, targets[i].scale);
    auto repaired = RepairMesh({.mesh = targets[i].mesh,
                                .script = &script,
                                .outline = request.outline,
                                .first_step = i * request.script->size(),
                                .step_count = targets.size() * request.script->size()},
                               progress, memory);
    if (auto* error = std::get_if<RepairError>(&repaired)) {
      return ObjectRepairError{std::move(*error), targets[i].object};
    }
    auto& outcome = std::get<RepairOutcome>(repaired);
    const bool stopped = outcome.was_stopped;
    if (outcome.mesh != targets[i].mesh) {
      result.outcomes.emplace(targets[i].mesh, std::move(outcome));
    }
    if (stopped || (i + 1 < targets.size() && progress.is_ending())) {
      result.was_stopped = true;
      break;
    }
  }
  for (Object& object : result.scene.objects) {
    if (std::ranges::find(request.objects, object.id) == request.objects.end()) {
      continue;
    }
    for (Part& part : object.parts) {
      const auto found = result.outcomes.find(part.mesh);
      if (found == result.outcomes.end()) {
        continue;
      }
      const Part before = part;
      part.mesh = found->second.mesh;
      part.ForgetSettings();
      CarryOver(part, before, found->second.sources);
    }
  }
  return result;
}

std::uint64_t EstimateMemory(const Scene& scene, const ObjectRepairRequest& request) {
  std::uint64_t result = 0;
  std::uint64_t finished = 0;  // What stays from the meshes before.
  for (const Target& target : FindTargets(scene, request)) {
    result = std::max(
        result,
        finished + EstimateRepairMemory(*target.mesh, ForScale(*request.script, target.scale)));
    finished += target.mesh->size_bytes();
  }
  return result;
}

}  // namespace mulciber
