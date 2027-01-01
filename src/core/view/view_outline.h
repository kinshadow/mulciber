#ifndef MULCIBER_CORE_VIEW_VIEW_OUTLINE_H_
#define MULCIBER_CORE_VIEW_VIEW_OUTLINE_H_

#include <array>
#include <cstdint>
#include <span>
#include <vector>

#include "core/view/element_brush.h"

namespace mulciber {

// A closed line that the user drew, for finding what is completely inside. Is quick also for
// millions of elements. What it goes around in several turns is inside too.
class ViewOutline {
 public:
  // The last place is connected to the first one.
  explicit ViewOutline(std::span<const ViewSpot> spots);

  // False if there is no area in it.
  bool has_area() const { return !rows_.empty(); }
  const ViewSpot& low() const { return low_; }
  const ViewSpot& high() const { return high_; }

  bool Contains(const ViewSpot& spot) const;
  // Whether the straight way between two places that are inside leaves it.
  bool Crosses(const ViewSpot& from, const ViewSpot& to) const;

 private:
  using Side = std::array<ViewSpot, 2>;

  // Of a grid over the whole area. Most cells are far from the line, and need no calculating.
  enum class Cell : std::uint8_t { kOutside, kInside, kNearLine };

  int RowOf(double y) const;
  int ColumnOf(double x) const;
  Cell& CellAt(int row, int column);
  Cell CellAt(int row, int column) const;
  void FillCells();
  bool IsInside(const ViewSpot& spot) const;

  ViewSpot low_;
  ViewSpot high_;
  // The sides that touch each of many rows of the same height, from `low_` to `high_`.
  std::vector<std::vector<Side>> rows_;
  std::vector<Cell> cells_;
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_VIEW_VIEW_OUTLINE_H_
