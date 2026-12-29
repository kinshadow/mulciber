#include "core/document/printed_surface.h"

#include <cstddef>
#include <optional>
#include <utility>
#include <variant>

namespace mulciber {

void AddPrintedSurface(const Object& object, const Matrix4& to_place, std::vector<Facet>& facets) {
  for (const Part& part : object.parts) {
    if (part.role != PartRole::kNormal) {
      continue;
    }
    const Matrix4 to_place_of_part = to_place * part.transform;
    std::vector<Vec3d> places;
    places.reserve(part.mesh->vertices().size());
    for (const Vec3f& vertex : part.mesh->vertices()) {
      places.push_back(to_place_of_part.TransformPoint(ToDouble(vertex)));
    }
    const std::size_t first = facets.size();
    double volume = 0;
    for (const Triangle& triangle : part.mesh->triangles()) {
      const Facet facet = {places[triangle[0]], places[triangle[1]], places[triangle[2]]};
      const Vec3d& start = places.front();
      volume += Dot(facet[0] - start, Cross(facet[1] - start, facet[2] - start));
      facets.push_back(facet);
    }
    if (volume < 0) {
      // Mirrored, or inside out in the file.
      for (std::size_t i = first; i < facets.size(); ++i) {
        std::swap(facets[i][1], facets[i][2]);
      }
    }
  }
}

bool IsInsideOut(const Mesh& mesh) {
  if (mesh.vertices().empty()) {
    return false;
  }
  const Vec3d start = ToDouble(mesh.vertices().front());
  double volume = 0;
  for (const Triangle& triangle : mesh.triangles()) {
    const Vec3d a = ToDouble(mesh.vertices()[triangle[0]]) - start;
    const Vec3d b = ToDouble(mesh.vertices()[triangle[1]]) - start;
    const Vec3d c = ToDouble(mesh.vertices()[triangle[2]]) - start;
    volume += Dot(a, Cross(b, c));
  }
  return volume < 0;
}

std::optional<PrintedSolid> FindPrintedSolid(const Object& object, const Matrix4& to_place,
                                             SolidProgress& progress) {
  SolidGroup group;
  for (const Part& part : object.parts) {
    if (part.role == PartRole::kNormal) {
      group.added.push_back({part.mesh, to_place * part.transform});
    } else if (part.role == PartRole::kNegative) {
      group.removed.push_back({part.mesh, to_place * part.transform});
    }
  }
  PrintedSolid result;
  if (group.added.size() > 1 || (!group.added.empty() && !group.removed.empty())) {
    const auto combined = CombineGroups({group}, BooleanOperation::kMerge, progress);
    if (progress.is_canceled()) {
      return std::nullopt;
    }
    if (const auto* solid = std::get_if<SolidMesh>(&combined)) {
      if (solid->mesh) {
        Object merged;
        merged.parts.emplace_back().mesh = solid->mesh;
        AddPrintedSurface(merged, {}, result.facets);
      }
      return result;
    }
    result.is_solid = false;
  }
  AddPrintedSurface(object, to_place, result.facets);
  return result;
}

}  // namespace mulciber
