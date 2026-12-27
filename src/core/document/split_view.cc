#include "core/document/split_view.h"

#include <algorithm>
#include <optional>

#include "core/geometry/plane_section.h"

namespace mulciber {

SplitView FindSplit(const Scene& scene, const Selection& objects, const Vec3d& point,
                    const Vec3d& normal) {
  SplitView result;
  for (const InstanceId& id : objects) {
    const auto object = std::ranges::find(scene.objects, id.object, &Object::id);
    if (object == scene.objects.end() || id.index >= object->instances.size()) {
      continue;
    }
    const Matrix4 world = scene.WorldTransform(object->instances[id.index]);
    PlaneSides sides;
    for (const Part& part : object->parts) {
      const Matrix4 transform = world * part.transform;
      const std::optional<MeshPlane> plane = PlaneForMesh(transform, point, normal);
      if (!plane) {
        continue;
      }
      const PlaneSides of_part = SidesOf(*part.mesh, *plane);
      sides.has_above = sides.has_above || of_part.has_above;
      sides.has_below = sides.has_below || of_part.has_below;
      if (of_part.is_cut()) {
        for (const auto& [from, to] : SectionLines(*part.mesh, *plane)) {
          result.lines.push_back({transform.TransformPoint(from), transform.TransformPoint(to)});
        }
      }
    }
    if (sides.is_cut()) {
      result.cut.insert(id);
    }
  }
  return result;
}

}  // namespace mulciber
