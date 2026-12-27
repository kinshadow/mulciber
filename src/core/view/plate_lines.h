#ifndef MULCIBER_CORE_VIEW_PLATE_LINES_H_
#define MULCIBER_CORE_VIEW_PLATE_LINES_H_

#include <vector>

#include "core/document/document.h"
#include "core/geometry/vector.h"

namespace mulciber {

struct PlateLook {
  bool shows_grid = true;
  double grid_step_mm = 10;
  bool shows_height = false;

  friend bool operator==(const PlateLook&, const PlateLook&) = default;
};

// Pairs of points from the front left corner of a plate: its edge, its grid, stripes where nothing
// can be printed, and how high the printer can go.
[[nodiscard]] std::vector<Vec3f> PlateLines(const Bed& bed, const PlateLook& look);

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_PLATE_LINES_H_
