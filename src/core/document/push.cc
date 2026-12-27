#include "core/document/push.h"

#include <cstddef>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/printed_surface.h"
#include "core/geometry/contact.h"

namespace mulciber {
std::optional<double> DistanceToPush(const Scene& scene, const Selection& selection,
                                     const PushOptions& options) {
  std::vector<Facet> moving;
  std::vector<Facet> still;
  for (const Object& object : scene.objects) {
    for (std::size_t i = 0; i < object.instances.size(); ++i) {
      const InstanceId id{object.id, i};
      if (selection.contains(id)) {
        AddPrintedSurface(object, scene.WorldTransform(object.instances[i]), moving);
      } else if (!options.hidden.contains(id)) {
        AddPrintedSurface(object, scene.WorldTransform(object.instances[i]), still);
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
