#include "core/geometry/sides.h"

#include <tuple>

namespace mulciber {

SideTable::SideTable(std::span<const Triangle> triangles, std::size_t vertex_count,
                     MemoryBudget& budget)
    : starts_(vertex_count + 1, 0, budget), entries_(triangles.size() * 3, Entry{}, budget) {
  for (const Triangle& triangle : triangles) {
    for (std::size_t i = 0; i < 3; ++i) {
      ++starts_[std::min(triangle[i], triangle[(i + 1) % 3]) + 1];
    }
  }
  for (std::size_t i = 0; i < vertex_count; ++i) {
    starts_[i + 1] += starts_[i];
  }
  BudgetVector<std::uint32_t> next(starts_);
  for (Side side = 0; side < entries_.size(); ++side) {
    const std::uint32_t from = SideStart(triangles, side);
    const std::uint32_t to = SideEnd(triangles, side);
    entries_[next[std::min(from, to)]++] = {std::max(from, to), side};
  }
  for (std::size_t i = 0; i < vertex_count; ++i) {
    std::ranges::sort(std::span(entries_).subspan(starts_[i], starts_[i + 1] - starts_[i]), {},
                      [](const Entry& entry) { return std::tuple(entry.other, entry.side); });
  }
}

BudgetVector<Side> SideTable::Across(MemoryBudget& budget) const {
  BudgetVector<Side> result(entries_.size(), kNoSide, budget);
  ForEachEdge([&result](std::span<const Entry> sides) {
    if (sides.size() == 2) {
      result[sides[0].side] = sides[1].side;
      result[sides[1].side] = sides[0].side;
    } else if (sides.size() > 2) {
      for (const Entry& entry : sides) {
        result[entry.side] = kManySides;
      }
    }
  });
  return result;
}

}  // namespace mulciber
