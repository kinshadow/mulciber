#include "core/document/repair_objects.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <memory>
#include <string_view>
#include <utility>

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

// How much of each corner is in `point`, which lies on the triangle.
std::array<double, 3> SharesOf(const Vec3d& point, const std::array<Vec3d, 3>& corners) {
  const Vec3d normal = Cross(corners[1] - corners[0], corners[2] - corners[0]);
  const double size = Dot(normal, normal);
  if (size == 0) {
    return {1, 0, 0};
  }
  const double second = Dot(Cross(point - corners[0], corners[2] - corners[0]), normal) / size;
  const double third = Dot(Cross(corners[1] - corners[0], point - corners[0]), normal) / size;
  return {1 - second - third, second, third};
}

Color Mixed(const std::array<Color, 3>& colors, const std::array<double, 3>& shares) {
  const auto mix = [&](std::uint8_t Color::*channel) {
    double value = 0;
    for (std::size_t i = 0; i < 3; ++i) {
      value += shares.at(i) * colors.at(i).*channel;
    }
    return static_cast<std::uint8_t>(std::lround(std::clamp(value, 0.0, 255.0)));
  };
  return {mix(&Color::red), mix(&Color::green), mix(&Color::blue), mix(&Color::alpha)};
}

// Painted in one piece. The last digit is the root of the tree, and its low bits say how many sides
// are divided. See docs/file-formats.md.
bool IsOnePiece(std::string_view text) {
  constexpr std::string_view kUndivided = "048C";
  return !text.empty() &&
         (kUndivided.find(text.back()) != std::string_view::npos || text.back() == 'c');
}

}  // namespace

SurfaceColorsPtr CarriedColors(const SurfaceColors& colors, const Mesh& old_mesh, const Mesh& mesh,
                               const std::vector<TriangleSource>& sources,
                               std::size_t& lost_painting) {
  constexpr std::size_t kNone = static_cast<std::size_t>(-1);
  std::vector<std::size_t> corners_at(old_mesh.triangles().size(), kNone);
  std::vector<std::size_t> painted_at(old_mesh.triangles().size(), kNone);
  for (std::size_t i = 0; i < colors.corners.size(); ++i) {
    corners_at[colors.corners[i].triangle] = i;
  }
  for (std::size_t i = 0; i < colors.painted.size(); ++i) {
    painted_at[colors.painted[i].triangle] = i;
  }
  SurfaceColors result;
  for (std::uint32_t i = 0; i < sources.size(); ++i) {
    const TriangleSource& source = sources[i];
    if (source.triangle == TriangleSource::kNew) {
      continue;
    }
    if (const std::size_t place = corners_at[source.triangle]; place != kNone) {
      SurfaceColors::Corners item = colors.corners[place];
      item.triangle = i;
      if (source.is_changed) {
        const Triangle& old = old_mesh.triangles()[source.triangle];
        const std::array<Vec3d, 3> places = {ToDouble(old_mesh.vertices()[old[0]]),
                                             ToDouble(old_mesh.vertices()[old[1]]),
                                             ToDouble(old_mesh.vertices()[old[2]])};
        const std::array<Color, 3> before = item.colors;
        for (std::size_t k = 0; k < 3; ++k) {
          const Vec3d point = ToDouble(mesh.vertices()[mesh.triangles()[i].at(k)]);
          item.colors.at(k) = Mixed(before, SharesOf(point, places));
        }
      }
      result.corners.push_back(item);
    }
    if (const std::size_t place = painted_at[source.triangle]; place != kNone) {
      const std::string_view text = colors.TextOf(colors.painted[place]);
      if (source.is_changed && !IsOnePiece(text)) {
        ++lost_painting;
        continue;
      }
      result.painted.push_back(
          {i, static_cast<std::uint32_t>(text.size()), result.paint_text.size()});
      result.paint_text += text;
    }
  }
  return result.empty() ? nullptr : std::make_shared<const SurfaceColors>(std::move(result));
}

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
      if (part.surface) {
        part.surface = CarriedColors(*part.surface, *part.mesh, *found->second.mesh,
                                     found->second.sources, result.lost_painting);
      }
      part.mesh = found->second.mesh;
      part.primitive.reset();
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
