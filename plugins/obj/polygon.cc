#include "obj/polygon.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <numeric>

namespace mulciber_plugins {
namespace {

struct Point {
  double x = 0;
  double y = 0;
};

// Twice the area. Positive if a, b and c turn left.
double Turn(const Point& a, const Point& b, const Point& c) {
  return (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
}

// Looks at the polygon along the axis from which it seems largest, and so that it turns left.
std::vector<Point> Flatten(std::span<const Position> corners) {
  // Newell's method. It also works for polygons that aren't quite flat.
  std::array<double, 3> normal{};
  for (std::size_t i = 0; i < corners.size(); ++i) {
    const Position& a = corners[i];
    const Position& b = corners[(i + 1) % corners.size()];
    for (std::size_t axis = 0; axis < 3; ++axis) {
      const std::size_t u = (axis + 1) % 3;
      const std::size_t v = (axis + 2) % 3;
      normal.at(axis) += (double{a.at(u)} - double{b.at(u)}) * (double{a.at(v)} + double{b.at(v)});
    }
  }
  std::size_t axis = 0;
  for (std::size_t i = 1; i < 3; ++i) {
    if (std::abs(normal.at(i)) > std::abs(normal.at(axis))) {
      axis = i;
    }
  }
  std::size_t u = (axis + 1) % 3;
  std::size_t v = (axis + 2) % 3;
  if (normal.at(axis) < 0) {
    std::swap(u, v);
  }
  std::vector<Point> points;
  points.reserve(corners.size());
  for (const Position& corner : corners) {
    points.push_back({corner.at(u), corner.at(v)});
  }
  return points;
}

bool IsEar(const std::vector<Point>& points, const std::vector<std::uint32_t>& left,
           std::size_t at) {
  const std::uint32_t before = left[(at + left.size() - 1) % left.size()];
  const std::uint32_t after = left[(at + 1) % left.size()];
  const Point& a = points[before];
  const Point& b = points[left[at]];
  const Point& c = points[after];
  if (Turn(a, b, c) <= 0) {
    return false;
  }
  return std::ranges::none_of(left, [&](std::uint32_t other) {
    if (other == before || other == left[at] || other == after) {
      return false;
    }
    const Point& p = points[other];
    return Turn(a, b, p) >= 0 && Turn(b, c, p) >= 0 && Turn(c, a, p) >= 0;
  });
}

}  // namespace

std::vector<std::array<std::uint32_t, 3>> DividePolygon(std::span<const Position> corners) {
  // Cutting off corners takes the square of their number, or more.
  constexpr std::size_t kMostToCut = 2'000;
  std::vector<std::array<std::uint32_t, 3>> result;
  if (corners.size() < 3) {
    return result;
  }
  result.reserve(corners.size() - 2);
  std::vector<std::uint32_t> left(corners.size());
  std::iota(left.begin(), left.end(), 0U);
  if (corners.size() > 3 && corners.size() <= kMostToCut) {
    const std::vector<Point> points = Flatten(corners);
    const auto turns_left = [&](std::uint32_t i) {
      const std::size_t count = points.size();
      return Turn(points[(i + count - 1) % count], points[i], points[(i + 1) % count]) > 0;
    };
    // Most have no notch, and are simply divided from one corner below.
    if (!std::ranges::all_of(left, turns_left)) {
      while (left.size() > 3) {
        std::size_t at = 0;
        while (at < left.size() && !IsEar(points, left, at)) {
          ++at;
        }
        if (at == left.size()) {
          break;  // It crosses itself, or has no area.
        }
        const std::size_t count = left.size();
        result.push_back({left[(at + count - 1) % count], left[at], left[(at + 1) % count]});
        left.erase(left.begin() + static_cast<std::ptrdiff_t>(at));
      }
    }
  }
  for (std::size_t i = 2; i < left.size(); ++i) {
    result.push_back({left[0], left[i - 1], left[i]});
  }
  return result;
}

}  // namespace mulciber_plugins
