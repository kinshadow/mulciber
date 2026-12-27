#include "core/document/push.h"

#include <cstddef>
#include <utility>
#include <vector>

#include "core/document/arrange.h"
#include "core/geometry/contact.h"

namespace mulciber {
namespace {

// Adds what will be printed of a copy, in the world, with the corners in the order for outside.
void AddSurface(const Object& object, const Matrix4& world, std::vector<Facet>& facets) {
  for (const Part& part : object.parts) {
    if (part.role != PartRole::kNormal) {
      continue;
    }
    const Matrix4 to_world = world * part.transform;
    std::vector<Vec3d> places;
    places.reserve(part.mesh->vertices().size());
    for (const Vec3f& vertex : part.mesh->vertices()) {
      places.push_back(to_world.TransformPoint(ToDouble(vertex)));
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

}  // namespace

std::optional<double> DistanceToPush(const Scene& scene, const Selection& selection,
                                     const PushOptions& options) {
  std::vector<Facet> moving;
  std::vector<Facet> still;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const InstanceId id{object.id, i};
      if (selection.contains(id)) {
        AddSurface(object, scene.WorldTransform(object.instances[i]), moving);
      } else if (!options.hidden.contains(id)) {
        AddSurface(object, scene.WorldTransform(object.instances[i]), still);
      }
    }
  }
  auto distance = DistanceUntilContact(moving, still, options.direction);
  constexpr double kDown = -0.999999;
  if (options.direction.z < kDown) {
    if (const auto bounds = ExactBounds(scene, selection)) {
      const double to_ground = bounds->minimum.z - options.ground_mm;
      if (to_ground >= 0 && (!distance || to_ground < *distance)) {
        distance = to_ground;
      }
    }
  }
  return distance;
}

}  // namespace mulciber
