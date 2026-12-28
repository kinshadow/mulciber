#include "core/geometry/bridge.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <utility>

namespace mulciber {
namespace {

// A band is a path through a grid. Its rows are the corners of the first outline, and its columns
// those of the second, backward and twice. One step goes along an edge of either outline, and adds
// the triangle between that edge and the corner of the other. The path has to go once around both.
//
// This is the method of Fuchs, Kedem and Uselton (1977): the best paths from two starts never need
// to cross, so each one found limits where the others have to be looked for.
class Bridge {
 public:
  Bridge(std::span<const Vec3d> first, std::span<const Vec3d> second)
      : first_(first),
        second_(second),
        rows_(first.size() + 1),
        columns_(2 * second.size() + 1),
        came_along_first_(rows_ * columns_) {}

  std::vector<Triangle> Find() {
    const std::size_t count = second_.size();
    const Path low = BestFrom(0, Path(rows_, 0), Path(rows_, columns_ - 1));
    // The same one, once around.
    Path high = low;
    for (std::size_t& column : high) {
      column += count;
    }
    Search(0, count, low, high);
    return Triangles();
  }

 private:
  // For each row, the last column in it.
  using Path = std::vector<std::size_t>;

  const Vec3d& First(std::size_t row) const { return first_[row % first_.size()]; }
  std::size_t SecondIndex(std::size_t column) const {
    const std::size_t count = second_.size();
    return count - 1 - column % count;
  }
  const Vec3d& Second(std::size_t column) const { return second_[SecondIndex(column)]; }

  static double Area(const Vec3d& a, const Vec3d& b, const Vec3d& c) {
    return Length(Cross(b - a, c - a)) / 2;
  }

  // Looks at the starts between two whose paths are known.
  void Search(std::size_t start, std::size_t end, const Path& low, const Path& high) {
    if (end - start < 2) {
      return;
    }
    const std::size_t middle = start + (end - start) / 2;
    const Path path = BestFrom(middle, low, high);
    Search(start, middle, low, path);
    Search(middle, end, path, high);
  }

  // The best path from (0, start) to (last, start + count) that stays between two others.
  Path BestFrom(std::size_t start, const Path& low, const Path& high) {
    constexpr double kNever = std::numeric_limits<double>::infinity();
    const std::size_t goal = start + second_.size();
    std::vector<double> costs(columns_, kNever);
    std::size_t previous_begin = 0;
    for (std::size_t row = 0; row < rows_; ++row) {
      // A path enters a row where it left the one before.
      const std::size_t begin = std::max(start, row == 0 ? 0 : low[row - 1]);
      const std::size_t end = std::min(goal, high[row]);
      std::fill(costs.begin() + static_cast<std::ptrdiff_t>(previous_begin),
                costs.begin() + static_cast<std::ptrdiff_t>(begin), kNever);
      previous_begin = begin;
      for (std::size_t column = begin; column <= end; ++column) {
        const double from_above =
            row == 0 ? (column == start ? 0 : kNever)
                     : costs[column] + Area(First(row - 1), First(row), Second(column));
        const double from_left =
            column == begin
                ? kNever
                : costs[column - 1] + Area(Second(column - 1), Second(column), First(row));
        costs[column] = std::min(from_above, from_left);
        came_along_first_[row * columns_ + column] = from_above <= from_left ? 1 : 0;
      }
    }

    Path path(rows_);
    std::vector<bool> steps;
    std::size_t row = rows_ - 1;
    std::size_t column = goal;
    path[row] = column;
    while (row > 0 || column > start) {
      const bool is_along_first = came_along_first_[row * columns_ + column] != 0;
      steps.push_back(is_along_first);
      if (is_along_first) {
        --row;
        path[row] = column;
      } else {
        --column;
      }
    }
    if (costs[goal] < best_cost_) {
      best_cost_ = costs[goal];
      best_start_ = start;
      best_steps_.assign(steps.rbegin(), steps.rend());
    }
    return path;
  }

  std::vector<Triangle> Triangles() const {
    const auto first = [&](std::size_t row) {
      return static_cast<std::uint32_t>(row % first_.size());
    };
    const auto second = [&](std::size_t column) {
      return static_cast<std::uint32_t>(first_.size() + SecondIndex(column));
    };
    std::vector<Triangle> triangles;
    triangles.reserve(best_steps_.size());
    std::size_t row = 0;
    std::size_t column = best_start_;
    for (const bool is_along_first : best_steps_) {
      // Every edge the other way than in the surface that it closes.
      if (is_along_first) {
        triangles.push_back({first(row + 1), first(row), second(column)});
        ++row;
      } else {
        triangles.push_back({second(column), second(column + 1), first(row)});
        ++column;
      }
    }
    return triangles;
  }

  std::span<const Vec3d> first_;
  std::span<const Vec3d> second_;
  std::size_t rows_;
  std::size_t columns_;
  std::vector<std::uint8_t> came_along_first_;
  double best_cost_ = std::numeric_limits<double>::infinity();
  std::size_t best_start_ = 0;
  std::vector<bool> best_steps_;
};

}  // namespace

std::optional<std::vector<Triangle>> BridgeOutlines(std::span<const Vec3d> first,
                                                    std::span<const Vec3d> second) {
  if (first.size() < 3 || second.size() < 3 || first.size() > kMaxBridgeCells / second.size()) {
    return std::nullopt;
  }
  return Bridge(first, second).Find();
}

}  // namespace mulciber
