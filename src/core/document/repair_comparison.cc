#include "core/document/repair_comparison.h"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <limits>
#include <utility>
#include <variant>
#include <vector>

#include "core/mesh_ops/runner/repair_change.h"

namespace mulciber {
namespace {

MeshPtr OnlyThese(const Mesh& mesh, const std::vector<std::uint32_t>& triangles) {
  constexpr std::uint32_t kUnused = std::numeric_limits<std::uint32_t>::max();
  std::vector<std::uint32_t> numbers(mesh.vertices().size(), kUnused);
  std::vector<Vec3f> vertices;
  std::vector<Triangle> result;
  result.reserve(triangles.size());
  for (const std::uint32_t triangle : triangles) {
    Triangle corners = mesh.triangles()[triangle];
    for (std::uint32_t& corner : corners) {
      std::uint32_t& number = numbers[corner];
      if (number == kUnused) {
        number = static_cast<std::uint32_t>(vertices.size());
        vertices.push_back(mesh.vertices()[corner]);
      }
      corner = number;
    }
    result.push_back(corners);
  }
  auto created = Mesh::Create(std::move(vertices), std::move(result));
  const auto* const made = std::get_if<MeshPtr>(&created);
  return made != nullptr ? *made : nullptr;
}

}  // namespace

std::shared_ptr<const RepairComparison> CompareRepair(
    const Scene& repaired, const std::map<MeshPtr, RepairOutcome>& outcomes,
    const std::function<bool()>& should_stop) {
  try {
    auto result = std::make_shared<RepairComparison>();
    auto scene = std::make_shared<Scene>(repaired);
    for (const auto& [before, outcome] : outcomes) {
      const std::optional<RepairChange> change = MeasureChange(*before, outcome, should_stop);
      if (!change) {
        return nullptr;
      }
      const MeshPtr gone = change->gone.empty() ? nullptr : OnlyThese(*before, change->gone);
      for (Object& object : scene->objects) {
        const std::size_t count = object.parts.size();
        for (std::size_t i = 0; i < count; ++i) {
          if (object.parts[i].mesh != outcome.mesh) {
            continue;
          }
          for (const Instance& instance : object.instances) {
            const Matrix4 world = repaired.WorldTransform(instance) * object.parts[i].transform;
            const std::array<Vec3d, 2> place = {world.TransformPoint(change->place[0]),
                                                world.TransformPoint(change->place[1])};
            const double distance = Length(place[1] - place[0]);
            if (distance > result->largest_mm) {
              result->largest_mm = distance;
              result->place = place;
            }
          }
          if (gone != nullptr) {
            Part part;
            part.mesh = gone;
            part.transform = object.parts[i].transform;
            part.role = PartRole::kNegative;  // Which is drawn see-through.
            object.parts.push_back(std::move(part));
          }
        }
      }
    }
    result->scene = std::move(scene);
    return result;
  } catch (const std::exception&) {
    return nullptr;
  }
}

}  // namespace mulciber
