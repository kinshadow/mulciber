#include "core/document/printed_surface.h"

#include <cstddef>
#include <utility>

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

}  // namespace mulciber
