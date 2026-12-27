#ifndef MULCIBER_CORE_GEOMETRY_SIDES_H_
#define MULCIBER_CORE_GEOMETRY_SIDES_H_

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>

#include "core/geometry/memory_budget.h"
#include "core/geometry/mesh.h"

namespace mulciber {

// The sides of the triangles of a mesh, and which of them lie on the same edge. Any number may.
// Corners count as joined if they have the same number, wherever they are.

// Side k of a triangle goes from corner k to the next one, and has the number 3 * triangle + k.
using Side = std::uint32_t;

inline constexpr Side kNoSide = std::numeric_limits<Side>::max();         // The edge is open.
inline constexpr Side kManySides = std::numeric_limits<Side>::max() - 1;  // Two or more others.

inline Side NextSide(Side side) { return side % 3 == 2 ? side - 2 : side + 1; }
inline Side PreviousSide(Side side) { return side % 3 == 0 ? side + 2 : side - 1; }
inline std::uint32_t SideStart(std::span<const Triangle> triangles, Side side) {
  return triangles[side / 3][side % 3];
}
inline std::uint32_t SideEnd(std::span<const Triangle> triangles, Side side) {
  return SideStart(triangles, NextSide(side));
}

// Finds edges by their two vertices.
class SideTable {
 public:
  struct Entry {
    std::uint32_t other = 0;  // The higher vertex of the edge.
    Side side = 0;
  };

  // The triangles must have three different corners each.
  SideTable(std::span<const Triangle> triangles, std::size_t vertex_count, MemoryBudget& budget);

  // Calls `visit` with a std::span<const Entry> of all sides on it, for each edge.
  template <typename Visit>
  void ForEachEdge(Visit visit) const {
    for (std::size_t vertex = 0; vertex + 1 < starts_.size(); ++vertex) {
      std::span<const Entry> rest = At(vertex);
      while (!rest.empty()) {
        const std::size_t count = CountFirst(rest);
        visit(rest.first(count));
        rest = rest.subspan(count);
      }
    }
  }

  // All sides on the edge between two vertices, in both directions.
  std::span<const Entry> Find(std::uint32_t a, std::uint32_t b) const {
    const auto found =
        std::ranges::equal_range(At(std::min(a, b)), std::max(a, b), {}, &Entry::other);
    return {found.begin(), found.end()};
  }

  // For each side, the other one on its edge, or kNoSide or kManySides.
  BudgetVector<Side> Across(MemoryBudget& budget) const;

  static std::uint64_t EstimateBytes(std::size_t triangle_count, std::size_t vertex_count) {
    return std::uint64_t{triangle_count} * 3 * sizeof(Entry) +
           (std::uint64_t{vertex_count} + 1) * sizeof(std::uint32_t) * 2;
  }

 private:
  std::span<const Entry> At(std::size_t vertex) const {
    return std::span(entries_).subspan(starts_[vertex], starts_[vertex + 1] - starts_[vertex]);
  }
  static std::size_t CountFirst(std::span<const Entry> entries) {
    std::size_t count = 1;
    while (count < entries.size() && entries[count].other == entries[0].other) {
      ++count;
    }
    return count;
  }

  BudgetVector<std::uint32_t> starts_;
  BudgetVector<Entry> entries_;  // In groups by the lower vertex, sorted by the higher one.
};

}  // namespace mulciber

#endif  // MULCIBER_CORE_GEOMETRY_SIDES_H_
