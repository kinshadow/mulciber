#ifndef MULCIBER_CORE_DOCUMENT_SPLIT_VIEW_H_
#define MULCIBER_CORE_DOCUMENT_SPLIT_VIEW_H_

#include <array>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/vector.h"

namespace mulciber {

// Where SplitObjects() would cut. Unlike that, it is fast enough to follow a plane that is dragged,
// and objects don't have to be solid.
struct SplitView {
  Selection cut;                            // The others are missed by the plane, and stay whole.
  std::vector<std::array<Vec3d, 2>> lines;  // Around what is cut, in the world.
};

[[nodiscard]] SplitView FindSplit(const Scene& scene, const Selection& objects, const Vec3d& point,
                                  const Vec3d& normal);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_SPLIT_VIEW_H_
