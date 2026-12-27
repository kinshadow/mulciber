#include "core/view/plate_lines.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace mulciber {
namespace {

class Lines {
 public:
  void Add(const Vec3d& from, const Vec3d& to) {
    points_.push_back(ToFloat(from));
    points_.push_back(ToFloat(to));
  }
  std::vector<Vec3f> Take() { return std::move(points_); }

 private:
  std::vector<Vec3f> points_;
};

// The corners of the edge, or enough points of it if it is round.
std::vector<Vec3d> EdgeOf(const Bed& bed) {
  if (!bed.is_round) {
    return {{0, 0, 0}, {bed.width_mm, 0, 0}, {bed.width_mm, bed.depth_mm, 0}, {0, bed.depth_mm, 0}};
  }
  constexpr int kPoints = 96;
  std::vector<Vec3d> result;
  for (int i = 0; i < kPoints; ++i) {
    const double angle = 2 * std::numbers::pi * i / kPoints;
    result.push_back(
        {bed.width_mm / 2 * (1 + std::cos(angle)), bed.depth_mm / 2 * (1 + std::sin(angle)), 0});
  }
  return result;
}

// Lines along one axis at every step along the other. `length` is of the lines, and `size` is how
// far they go on.
template <typename Add>
void AddGrid(double size, double length, double step, bool is_round, Add add) {
  constexpr int kMostLines = 2000;
  for (int i = 1; i * step < size - 1e-6 && i < kMostLines; ++i) {
    const double at = i * step;
    double half = length / 2;
    if (is_round) {
      const double from_middle = 2 * at / size - 1;
      half *= std::sqrt(std::max(1 - from_middle * from_middle, 0.0));
    }
    add(at, length / 2 - half, length / 2 + half);
  }
}

void AddStripes(const Bounds& area, Lines& lines) {
  constexpr double kStepMm = 4;
  const Vec3d size = area.size();
  const double step = std::max(kStepMm, (size.x + size.y) / 500);
  for (int i = 1; i * step < size.x + size.y; ++i) {
    const double at = i * step;
    // From the front edge or the right one, up to the left.
    const Vec3d from{std::min(at, size.x), std::max(at - size.x, 0.0), 0};
    const Vec3d to{std::max(at - size.y, 0.0), std::min(at, size.y), 0};
    lines.Add(area.minimum + from, area.minimum + to);
  }
  const Vec3d right{size.x, 0, 0};
  const Vec3d back{0, size.y, 0};
  lines.Add(area.minimum, area.minimum + right);
  lines.Add(area.minimum + right, area.minimum + right + back);
  lines.Add(area.minimum + right + back, area.minimum + back);
  lines.Add(area.minimum + back, area.minimum);
}

}  // namespace

std::vector<Vec3f> PlateLines(const Bed& bed, const PlateLook& look) {
  Lines lines;
  const std::vector<Vec3d> edge = EdgeOf(bed);
  const Vec3d top{0, 0, bed.height_mm};
  for (std::size_t i = 0; i < edge.size(); ++i) {
    const Vec3d& next = edge[(i + 1) % edge.size()];
    lines.Add(edge[i], next);
    if (look.shows_height) {
      lines.Add(edge[i] + top, next + top);
      if (i % (edge.size() / 4) == 0) {
        lines.Add(edge[i], edge[i] + top);
      }
    }
  }
  if (look.shows_grid && look.grid_step_mm > 0) {
    AddGrid(bed.width_mm, bed.depth_mm, look.grid_step_mm, bed.is_round,
            [&lines](double at, double from, double to) { lines.Add({at, from, 0}, {at, to, 0}); });
    AddGrid(bed.depth_mm, bed.width_mm, look.grid_step_mm, bed.is_round,
            [&lines](double at, double from, double to) { lines.Add({from, at, 0}, {to, at, 0}); });
  }
  for (const Bounds& area : bed.blocked) {
    AddStripes(area, lines);
  }
  return lines.Take();
}

}  // namespace mulciber
