// Turns lines with a width into areas.
#ifndef MULCIBER_PLUGINS_SVG_STROKE_H_
#define MULCIBER_PLUGINS_SVG_STROKE_H_

#include <manifold/common.h>

#include <vector>

#include "svg/path.h"

namespace mulciber_svg {

enum class Cap { kButt, kRound, kSquare };
enum class Join { kMiter, kRound, kBevel };

struct Pen {
  double width = 1;
  Cap cap = Cap::kButt;
  Join join = Join::kMiter;
  double miter_limit = 4;
  // Lengths of dashes and gaps in turn, or empty. Must have an even number of them.
  std::vector<double> dashes = {};
  double dash_offset = 0;
};

// Loops around everything that the pen draws. A point is inside if they go around it.
manifold::Polygons Outline(const std::vector<Line>& lines, const Pen& pen, double tolerance);

}  // namespace mulciber_svg

#endif  // MULCIBER_PLUGINS_SVG_STROKE_H_
