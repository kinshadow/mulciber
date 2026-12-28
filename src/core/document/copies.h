#ifndef MULCIBER_CORE_DOCUMENT_COPIES_H_
#define MULCIBER_CORE_DOCUMENT_COPIES_H_

#include <array>
#include <cstddef>
#include <functional>
#include <optional>
#include <span>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/document.h"

namespace mulciber {

// Several copies at once: in rows, in a circle, or mirrored (TR7, DT10). Each is described by what
// has to be done with the original, in the world, to get there.

// No more than this many copies are made at once, with the original.
inline constexpr int kMostCopies = 1000;

struct GridCopies {
  // Along x, y and z, with the original. At least 1.
  std::array<int, 3> counts = {2, 1, 1};
  // Between one copy and the next. Negative if they should overlap.
  std::array<double, 3> gaps_mm = {5, 5, 0};
};
// `size` is that of the original. Empty if there would be too many.
[[nodiscard]] std::vector<Matrix4> ChangesFor(const GridCopies& grid, const Vec3d& size);

struct CircleCopies {
  int count = 6;  // With the original.
  Vec3d center;   // Any point on the axis.
  Vec3d axis = {0, 0, 1};
  // From the original to the last one, counterclockwise if the axis points at the viewer. A whole
  // turn is divided evenly, so that the last one isn't at the place of the first.
  double sweep_degrees = 360;
  bool turns_along = true;  // Otherwise, all look the same way as the original.
};
// `middle` is that of the original. Empty if there would be too many.
[[nodiscard]] std::vector<Matrix4> ChangesFor(const CircleCopies& circle, const Vec3d& middle);

// Turns everything over to the other side of a plane. `normal` has length 1.
[[nodiscard]] Matrix4 MirroringAt(const Vec3d& point, const Vec3d& normal);

// Adds a copy of the selection for each of the changes, all of them independent objects. Or if
// `part` is given, which is one of the only copy in `selection`, adds copies of this part to its
// object. Then nothing is in `added`. Nothing if one would be too far away.
[[nodiscard]] std::optional<Added> WithChangedCopies(const Scene& scene, const Selection& selection,
                                                     std::optional<std::size_t> part,
                                                     std::span<const Matrix4> changes,
                                                     const std::function<ObjectId()>& new_id);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_COPIES_H_
