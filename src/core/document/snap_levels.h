#ifndef MULCIBER_CORE_DOCUMENT_SNAP_LEVELS_H_
#define MULCIBER_CORE_DOCUMENT_SNAP_LEVELS_H_

#include <array>
#include <cstddef>
#include <optional>
#include <vector>

#include "core/document/arrange.h"
#include "core/document/document.h"

namespace mulciber {

// The places along the axes of the world that something snaps to while it is dragged (DT7).
struct SnapLevels {
  struct Level {
    double place = 0;
    std::size_t other = 0;   // In `others`.
    bool is_middle = false;  // Of the other object, so only a middle goes there.
  };

  std::vector<Bounds> others;
  std::array<std::vector<Level>, 3> along;  // For each axis.
};

// The sides and middles of all copies that aren't in `left_out`, and their largest flat faces that
// are square to an axis, such as steps. Looks at every triangle. Can be called from any thread.
[[nodiscard]] SnapLevels FindSnapLevels(const Scene& scene, const Selection& left_out);

struct LevelSnap {
  double movement = 0;
  SnapLevels::Level level;
};
// Changes a movement so that a side of `moved` comes to a side, or its middle to a middle, if one
// is no more than `reach_mm` away. `moved` is where it was before the movement. Of several, takes
// the nearest, and of those at the same place, the one of the nearest object.
[[nodiscard]] std::optional<LevelSnap> SnappedToLevel(const SnapLevels& levels, const Bounds& moved,
                                                      Axis axis, double movement, double reach_mm);

}  // namespace mulciber

#endif  // MULCIBER_CORE_DOCUMENT_SNAP_LEVELS_H_
