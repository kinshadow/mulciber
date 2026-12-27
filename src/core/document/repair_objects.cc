#include "core/document/repair_objects.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <utility>

#include "core/document/carried_surface.h"

namespace mulciber {
namespace {

struct Target {
  MeshPtr mesh;
  ObjectId object{};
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
        result.push_back({part.mesh, object.id});
      }
    }
  }
  return result;
}

// Sets the colors and painting of `part`, which has its new mesh, to those of `before`.
void CarryOver(Part& part, const Part& before, const std::vector<TriangleSource>& sources) {
  std::vector<SolidTriangle> origins;
  origins.reserve(sources.size());
  for (const TriangleSource& source : sources) {
    const bool is_new = source.triangle == TriangleSource::kNew;
    origins.push_back(is_new ? SolidTriangle{1, 0} : SolidTriangle{0, source.triangle});
  }
  const std::array<SurfaceSource, 1> from = {
      SurfaceSource{.part = &before, .transform = {}, .filament = {}, .has_attributes = true}};
  CarrySurface(part, origins, from, FinestPaint(part.transform));
}

}  // namespace

std::variant<ObjectRepair, ObjectRepairError> RepairObjects(const Scene& scene,
                                                            const ObjectRepairRequest& request,
                                                            RepairProgress& progress,
                                                            MemoryBudget& memory) {
  const std::vector<Target> targets = FindTargets(scene, request);
  ObjectRepair result{.scene = scene, .outcomes = {}};
  for (std::size_t i = 0; i < targets.size(); ++i) {
    auto repaired = RepairMesh({.mesh = targets[i].mesh,
                                .script = request.script,
                                .outline = request.outline,
                                .first_step = i * request.script->size(),
                                .step_count = targets.size() * request.script->size()},
                               progress, memory);
    if (auto* error = std::get_if<RepairError>(&repaired)) {
      return ObjectRepairError{std::move(*error), targets[i].object};
    }
    auto& outcome = std::get<RepairOutcome>(repaired);
    if (outcome.mesh != targets[i].mesh) {
      result.outcomes.emplace(targets[i].mesh, std::move(outcome));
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
      part.primitive.reset();
      CarryOver(part, before, found->second.sources);
    }
  }
  return result;
}

std::uint64_t EstimateMemory(const Scene& scene, const ObjectRepairRequest& request) {
  std::uint64_t result = 0;
  std::uint64_t finished = 0;  // What stays from the meshes before.
  for (const Target& target : FindTargets(scene, request)) {
    result = std::max(result, finished + EstimateRepairMemory(*target.mesh, *request.script));
    finished += target.mesh->size_bytes();
  }
  return result;
}

}  // namespace mulciber
