#include "core/document/thicken_objects.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <map>
#include <memory>
#include <new>
#include <optional>
#include <span>
#include <utility>

#include "core/document/object_operation.h"
#include "core/geometry/joined_vertices.h"
#include "core/mesh_ops/runner/operations.h"

namespace mulciber {
namespace {

using Run = std::variant<OperationResult, OperationError>;

void Mark(const Mesh& mesh, std::span<const std::uint32_t> triangles, const Matrix4& world,
          std::vector<Facet>& marked) {
  marked.reserve(marked.size() + triangles.size());
  for (const std::uint32_t triangle : triangles) {
    const Triangle& t = mesh.triangles()[triangle];
    const auto place = [&](std::size_t corner) {
      return world.TransformPoint(ToDouble(mesh.vertices()[t.at(corner)]));
    };
    marked.push_back({place(0), place(1), place(2)});
  }
}

// The sides that only one of these has.
std::vector<std::array<Vec3d, 2>> BorderOf(std::span<const Facet> facets) {
  using Place = std::array<double, 3>;
  const auto place = [](const Vec3d& p) { return Place{p.x, p.y, p.z}; };
  struct Side {
    std::array<Place, 2> key;  // The same from both sides.
    std::array<Vec3d, 2> ends;
  };
  std::vector<Side> sides;
  sides.reserve(facets.size() * 3);
  for (const Facet& facet : facets) {
    for (std::size_t k = 0; k < 3; ++k) {
      const Vec3d& from = facet.at(k);
      const Vec3d& to = facet.at((k + 1) % 3);
      const auto [low, high] = std::minmax({place(from), place(to)});
      sides.push_back({.key = {low, high}, .ends = {from, to}});
    }
  }
  std::ranges::sort(sides, {}, &Side::key);
  std::vector<std::array<Vec3d, 2>> result;
  for (std::size_t i = 0; i < sides.size(); ++i) {
    const bool is_shared = (i > 0 && sides[i].key == sides[i - 1].key) ||
                           (i + 1 < sides.size() && sides[i].key == sides[i + 1].key);
    if (!is_shared) {
      result.push_back(sides[i].ends);
    }
  }
  return result;
}

void Replace(Part& part, const OperationResult& done) {
  const Part before = part;
  part.mesh = done.mesh;
  part.ForgetSettings();
  CarryOver(part, before, done.sources);
}

}  // namespace

std::variant<ThickenedObjects, ObjectChangeError> ThickenObjects(
    const Scene& scene, const ThickenObjectsRequest& request, SolidProgress& progress,
    MemoryBudget& memory) {
  const MeshOperation* const operation = FindOperation("thicken");
  if (operation == nullptr) {
    return ObjectChangeError::kNotInThisBuild;
  }
  try {
    ThickenedObjects result;
    result.scene = scene;
    std::size_t part_count = 0;
    for (const Object& object : scene.objects) {
      part_count += IsChosen(object, request.objects) ? object.parts.size() : 0;
    }
    // Parts that shared a mesh still do, unless they have different sizes.
    std::map<std::pair<MeshPtr, OperationSettings>, Run> known;
    std::size_t step = 0;
    for (Object& object : result.scene.objects) {
      if (!IsChosen(object, request.objects) || object.instances.empty()) {
        continue;
      }
      for (Part& part : object.parts) {
        progress.StartStep(step++, part_count);
        const Matrix4 world = scene.WorldTransform(object.instances.front()) * part.transform;
        const std::optional<OperationSettings> settings = ThickenSettings(world, request.how);
        if (part.role != PartRole::kNormal || !settings) {
          continue;
        }
        const std::optional<HollowSide> side = FindHollowSide(*part.mesh, {}, world, memory);
        if (!side) {
          continue;  // It is closed.
        }
        result.sides.push_back(*side);
        const std::pair key(part.mesh, *settings);
        auto found = known.find(key);
        if (found == known.end()) {
          ObjectOperationContext context(memory, progress);
          const MeshPtr joined =
              operation->info().needs_joined ? WithJoinedVertices(*part.mesh, memory) : nullptr;
          found = known
                      .emplace(key, operation->Run(joined ? *joined : *part.mesh, {}, *settings,
                                                   context))
                      .first;
        }
        if (const auto* const error = std::get_if<OperationError>(&found->second)) {
          if (error->kind != OperationError::Kind::kFailed || error->where.empty()) {
            return ErrorFor(*error);
          }
          // Goes on, to find all such places.
          if (!result.is_refused) {
            result.is_refused = true;
            result.marked.clear();
          }
          Mark(*part.mesh, error->where, world, result.marked);
          continue;
        }
        const auto& done = std::get<OperationResult>(found->second);
        if (!done.mesh || result.is_refused) {
          continue;
        }
        result.is_changed = true;
        result.fixed += done.fixed;
        result.short_of += done.short_of;
        result.cut_away += done.cut_away;
        if (done.short_of > 0) {
          Mark(*done.mesh, done.selected.triangles, world, result.marked);
        }
        Replace(part, done);
      }
      KeepOnGround(scene, request.ground_mm, object);
    }
    result.marked_border = BorderOf(result.marked);
    if (result.is_refused) {
      result.scene = scene;
      result.is_changed = false;
    }
    return result;
  } catch (const std::bad_alloc&) {
    return ObjectChangeError::kOutOfMemory;
  } catch (const std::exception&) {
    return ObjectChangeError::kFailed;
  }
}

}  // namespace mulciber
