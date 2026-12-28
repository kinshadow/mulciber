#ifndef MULCIBER_CORE_DOCUMENT_BALANCE_H_
#define MULCIBER_CORE_DOCUMENT_BALANCE_H_

#include <optional>
#include <vector>

#include "core/document/document.h"
#include "core/geometry/nearest.h"
#include "core/geometry/solids.h"

namespace mulciber {

// Whether an object stays upright by itself (DT17), if it is equally dense everywhere.
struct Balance {
  Vec3d center;  // The center of mass, in the world.
  bool is_on_ground = false;
  // What it stands on: the corners around all places where it touches the ground, counterclockwise
  // as seen from above. Fewer than three if it stands on a point or an edge.
  std::vector<Vec3d> base = {};
  // How far it can lean before it falls. 0 if it falls by itself.
  double lean_degrees = 0;

  bool falls() const { return is_on_ground && lean_degrees <= 0; }
};

// Nothing if the surface isn't closed, nothing of it is printed, or it was canceled. May take long,
// and can run in any thread.
[[nodiscard]] std::optional<Balance> FindBalance(const Object& object, const Matrix4& world,
                                                 double ground_mm, SolidProgress& progress);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_BALANCE_H_
