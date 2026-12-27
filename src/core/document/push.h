#ifndef MULCIBER_CORE_DOCUMENT_PUSH_H_
#define MULCIBER_CORE_DOCUMENT_PUSH_H_

#include <optional>

#include "core/document/document.h"
#include "core/geometry/vector.h"

namespace mulciber {

struct PushOptions {
  Vec3d direction = {1, 0, 0};  // In the world, with length 1.
  // What isn't in the way.
  Selection hidden = {};
  // Stops what goes down.
  double ground_mm = 0;
};
// How far the selected copies can go together until one of them touches something else, by their
// real shape (DT4). 0 if they touch already. Nothing if nothing is in the way.
[[nodiscard]] std::optional<double> DistanceToPush(const Scene& scene, const Selection& selection,
                                                   const PushOptions& options);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_PUSH_H_
