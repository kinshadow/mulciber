#ifndef MULCIBER_CORE_DOCUMENT_SCREW_PLACE_H_
#define MULCIBER_CORE_DOCUMENT_SCREW_PLACE_H_

#include <optional>

#include "core/document/document.h"
#include "core/geometry/screw_hole.h"
#include "core/geometry/vector.h"

namespace mulciber {

// Where a hole begins, in the world (DT8).
struct ScrewPlace {
  Vec3d point;
  Vec3d outward = {0, 0, 1};  // From the face. Has length 1.
};

// From the axes of MakeScrewHole() to the world. On a face that doesn't lie flat, x is level, and y
// goes up. On others, y goes to the back.
[[nodiscard]] Matrix4 ScrewToWorld(const ScrewPlace& place);

// How deep a hole must go, each a little more than needed.
struct ScrewDepths {
  // Through the material that begins at the face, but not into what comes after a space. Nothing if
  // there is no end, as in a mesh that isn't closed.
  std::optional<double> wall_mm;
  double all_mm = 0;  // Through the whole object.
};
// Looks at every triangle of the object, without its holes. Nothing if there is no such copy.
[[nodiscard]] std::optional<ScrewDepths> DepthsAt(const Scene& scene, const InstanceId& copy,
                                                  const ScrewPlace& place, const ScrewHole& hole);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_SCREW_PLACE_H_
