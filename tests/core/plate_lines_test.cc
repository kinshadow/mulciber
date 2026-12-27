#include "core/view/plate_lines.h"

#include <gtest/gtest.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace mulciber {
namespace {

std::size_t Count(const Bed& bed, const PlateLook& look) {
  return PlateLines(bed, look).size() / 2;
}

TEST(PlateLinesTest, HasOnlyWhatIsWanted) {
  const Bed bed{100, 50, 200};
  EXPECT_EQ(Count(bed, {.shows_grid = false}), 4U);
  // The edge counts once, also if the size is a multiple of the step.
  EXPECT_EQ(Count(bed, {.grid_step_mm = 10}), 4U + 9 + 4);
  EXPECT_EQ(Count(bed, {.grid_step_mm = 30}), 4U + 3 + 1);
  EXPECT_EQ(Count(bed, {.shows_grid = false, .shows_height = true}), 12U);
}

TEST(PlateLinesTest, ARoundPlateHasNothingOutsideItsEdge) {
  Bed bed{100, 80, 200};
  bed.is_round = true;
  for (const Vec3f& point : PlateLines(bed, {.shows_height = true})) {
    EXPECT_LE(std::hypot((point.x - 50) / 50, (point.y - 40) / 40), 1 + 1e-5);
  }
}

TEST(PlateLinesTest, StripesStayInsideTheirArea) {
  Bed bed{100, 100, 100};
  const std::size_t without = PlateLines(bed, {}).size();
  bed.blocked = {{{10, 20, 0}, {28, 60, 0}}};
  const std::vector<Vec3f> points = PlateLines(bed, {});
  ASSERT_GT(points.size(), without + 20);
  for (std::size_t i = without; i < points.size(); ++i) {
    EXPECT_GE(points[i].x, 10 - 1e-3);
    EXPECT_LE(points[i].x, 28 + 1e-3);
    EXPECT_GE(points[i].y, 20 - 1e-3);
    EXPECT_LE(points[i].y, 60 + 1e-3);
  }
}

}  // namespace
}  // namespace mulciber
