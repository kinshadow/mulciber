#include "core/view/view_outline.h"

#include <algorithm>
#include <cstddef>

namespace mulciber {
namespace {

constexpr int kRowCount = 512;
constexpr int kColumnCount = 512;

// Positive if `spot` is on one side of the line, and negative if it is on the other.
double SideOf(const ViewSpot& from, const ViewSpot& to, const ViewSpot& spot) {
  return ((to.x - from.x) * (spot.y - from.y)) - ((spot.x - from.x) * (to.y - from.y));
}

// Where the way between two places is at a height, or the nearer end of it. They are not level.
double XAt(const ViewSpot& from, const ViewSpot& to, double y) {
  const double part = std::clamp((y - from.y) / (to.y - from.y), 0.0, 1.0);
  return from.x + (part * (to.x - from.x));
}

}  // namespace

ViewOutline::ViewOutline(std::span<const ViewSpot> spots) {
  if (spots.size() < 3) {
    return;
  }
  low_ = high_ = spots.front();
  for (const ViewSpot& spot : spots) {
    low_ = {.x = std::min(low_.x, spot.x), .y = std::min(low_.y, spot.y)};
    high_ = {.x = std::max(high_.x, spot.x), .y = std::max(high_.y, spot.y)};
  }
  if (!(high_.x > low_.x && high_.y > low_.y)) {
    return;
  }
  rows_.resize(kRowCount);
  for (std::size_t i = 0; i < spots.size(); ++i) {
    const Side side = {spots[i], spots[(i + 1) % spots.size()]};
    const auto [first, last] = std::minmax({RowOf(side[0].y), RowOf(side[1].y)});
    for (int row = first; row <= last; ++row) {
      rows_[static_cast<std::size_t>(row)].push_back(side);
    }
  }
  FillCells();
}

int ViewOutline::RowOf(double y) const {
  const double row = (y - low_.y) / (high_.y - low_.y) * kRowCount;
  return static_cast<int>(std::clamp(row, 0.0, kRowCount - 1.0));
}

int ViewOutline::ColumnOf(double x) const {
  const double column = (x - low_.x) / (high_.x - low_.x) * kColumnCount;
  return static_cast<int>(std::clamp(column, 0.0, kColumnCount - 1.0));
}

ViewOutline::Cell& ViewOutline::CellAt(int row, int column) {
  return cells_[(static_cast<std::size_t>(row) * kColumnCount) + static_cast<std::size_t>(column)];
}

ViewOutline::Cell ViewOutline::CellAt(int row, int column) const {
  return cells_[(static_cast<std::size_t>(row) * kColumnCount) + static_cast<std::size_t>(column)];
}

void ViewOutline::FillCells() {
  const double width = (high_.x - low_.x) / kColumnCount;
  const double height = (high_.y - low_.y) / kRowCount;
  cells_.assign(static_cast<std::size_t>(kRowCount) * kColumnCount, Cell::kOutside);
  for (int row = 0; row < kRowCount; ++row) {
    const double top = low_.y + (row * height);
    for (const auto& [from, to] : rows_[static_cast<std::size_t>(row)]) {
      // Where the side is while it is in this row. One cell more on both ends is always enough.
      const double a = from.y == to.y ? from.x : XAt(from, to, top);
      const double b = from.y == to.y ? to.x : XAt(from, to, top + height);
      const int first = std::max(ColumnOf(std::min(a, b)) - 1, 0);
      const int last = std::min(ColumnOf(std::max(a, b)) + 1, kColumnCount - 1);
      for (int column = first; column <= last; ++column) {
        CellAt(row, column) = Cell::kNearLine;
      }
    }
    // Between two places near the line, all cells are alike.
    bool is_known = false;
    Cell same = Cell::kOutside;
    for (int column = 0; column < kColumnCount; ++column) {
      if (CellAt(row, column) == Cell::kNearLine) {
        is_known = false;
        continue;
      }
      if (!is_known) {
        is_known = true;
        same = IsInside({.x = low_.x + ((column + 0.5) * width), .y = top + (height / 2)})
                   ? Cell::kInside
                   : Cell::kOutside;
      }
      CellAt(row, column) = same;
    }
  }
}

bool ViewOutline::Contains(const ViewSpot& spot) const {
  if (!has_area() || spot.x < low_.x || spot.x > high_.x || spot.y < low_.y || spot.y > high_.y) {
    return false;
  }
  const Cell cell = CellAt(RowOf(spot.y), ColumnOf(spot.x));
  return cell == Cell::kNearLine ? IsInside(spot) : cell == Cell::kInside;
}

bool ViewOutline::IsInside(const ViewSpot& spot) const {
  int turns = 0;
  for (const auto& [from, to] : rows_[static_cast<std::size_t>(RowOf(spot.y))]) {
    if (from.y <= spot.y && to.y > spot.y && SideOf(from, to, spot) > 0) {
      ++turns;
    } else if (to.y <= spot.y && from.y > spot.y && SideOf(from, to, spot) < 0) {
      --turns;
    }
  }
  return turns != 0;
}

bool ViewOutline::Crosses(const ViewSpot& from, const ViewSpot& to) const {
  if (!has_area()) {
    return false;
  }
  const auto [first, last] = std::minmax({RowOf(from.y), RowOf(to.y)});
  const auto [left, right] = std::minmax({ColumnOf(from.x), ColumnOf(to.x)});
  constexpr int kFew = 4;
  if (last - first < kFew && right - left < kFew) {
    bool is_near = false;
    for (int row = first; row <= last; ++row) {
      for (int column = left; column <= right; ++column) {
        is_near = is_near || CellAt(row, column) == Cell::kNearLine;
      }
    }
    if (!is_near) {
      return false;
    }
  }
  for (int row = first; row <= last; ++row) {
    for (const auto& [a, b] : rows_[static_cast<std::size_t>(row)]) {
      if ((SideOf(a, b, from) > 0) != (SideOf(a, b, to) > 0) &&
          (SideOf(from, to, a) > 0) != (SideOf(from, to, b) > 0)) {
        return true;
      }
    }
  }
  return false;
}

}  // namespace mulciber
