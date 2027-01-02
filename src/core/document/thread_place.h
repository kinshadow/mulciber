#ifndef MULCIBER_CORE_DOCUMENT_THREAD_PLACE_H_
#define MULCIBER_CORE_DOCUMENT_THREAD_PLACE_H_

#include <optional>

#include "core/document/document.h"
#include "core/document/screw_place.h"
#include "core/geometry/mesh_features.h"
#include "core/geometry/vector.h"

namespace mulciber {

// The wall of a hole or a pin that gets a thread (DT18).
struct RoundWall {
  ScrewPlace start;  // In the middle of an open end, if there is one.
  double length = 0;
  double width = 0;
  bool is_hole = false;
  bool is_open_at_start = false;  // A screw can go in there, or a nut onto it.
  bool is_open_at_end = false;
};

// `round` is a feature of that object, in the world. If both ends are open, the thread starts at
// the one nearer to `clicked`. Looks at every triangle of the object, without its holes. Nothing if
// the wall doesn't go around, or there is no such copy.
[[nodiscard]] std::optional<RoundWall> FindRoundWall(const Scene& scene, const InstanceId& copy,
                                                     const Feature& round, const Vec3d& clicked);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_THREAD_PLACE_H_
