#include "core/geometry/surface_finder.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

namespace mulciber {
namespace {

// So that rounding never leaves out the nearest triangle. Points of the grid that two blocks share
// must have exactly the same distance in both.
constexpr double kMargin = 1 + 1e-9;

double At(const Vec3d& v, std::size_t axis) { return axis == 0 ? v.x : axis == 1 ? v.y : v.z; }

double SquareTo(const Box& box, const Vec3d& p) {
  double result = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    const double gap =
        std::max({static_cast<double>(box.minimum[i]) - At(p, i), At(p, i) - box.maximum[i], 0.0});
    result += gap * gap;
  }
  return result;
}

std::vector<Box> BoxesOf(std::span<const Vec3f> vertices, std::span<const Triangle> triangles) {
  std::vector<Box> result(triangles.size());
  for (std::size_t i = 0; i < result.size(); ++i) {
    for (const std::uint32_t corner : triangles[i]) {
      result[i].Add(vertices[corner]);
    }
  }
  return result;
}

}  // namespace

Vec3d NearestOnFacet(const Vec3d& p, const Facet& facet) {
  const auto& [a, b, c] = facet;
  const Vec3d ab = b - a;
  const Vec3d ac = c - a;
  const double ab_a = Dot(ab, p - a);
  const double ac_a = Dot(ac, p - a);
  if (ab_a <= 0 && ac_a <= 0) {
    return a;
  }
  const double ab_b = Dot(ab, p - b);
  const double ac_b = Dot(ac, p - b);
  if (ab_b >= 0 && ac_b <= ab_b) {
    return b;
  }
  const double beside_ab = ab_a * ac_b - ab_b * ac_a;
  if (beside_ab <= 0 && ab_a >= 0 && ab_b <= 0) {
    return a + ab * (ab_a / (ab_a - ab_b));
  }
  const double ab_c = Dot(ab, p - c);
  const double ac_c = Dot(ac, p - c);
  if (ac_c >= 0 && ab_c <= ac_c) {
    return c;
  }
  const double beside_ac = ab_c * ac_a - ab_a * ac_c;
  if (beside_ac <= 0 && ac_a >= 0 && ac_c <= 0) {
    return a + ac * (ac_a / (ac_a - ac_c));
  }
  const double beside_bc = ab_b * ac_c - ab_c * ac_b;
  if (beside_bc <= 0 && ac_b - ab_b >= 0 && ab_c - ac_c >= 0) {
    return b + (c - b) * ((ac_b - ab_b) / ((ac_b - ab_b) + (ab_c - ac_c)));
  }
  const double scale = 1 / (beside_bc + beside_ac + beside_ab);
  return a + ab * (beside_ac * scale) + ac * (beside_ab * scale);
}

SurfaceFinder::SurfaceFinder(std::span<const Vec3f> vertices, std::span<const Triangle> triangles)
    : tree_(BoxesOf(vertices, triangles)) {
  facets_.reserve(triangles.size());
  for (const Triangle& t : triangles) {
    facets_.push_back(
        {ToDouble(vertices[t[0]]), ToDouble(vertices[t[1]]), ToDouble(vertices[t[2]])});
  }
}

NearestPlace SurfaceFinder::NearestTo(const Vec3d& p, double limit) const {
  struct Waiting {
    double square = 0;
    std::size_t node = 0;
  };
  std::array<Waiting, 128> waiting;  // Two for each level are enough.
  std::size_t count = 0;
  waiting[count++] = {SquareTo(tree_.node(1), p), 1};
  double best = limit * limit;
  NearestPlace result;
  while (count > 0) {
    const Waiting next = waiting.at(--count);
    if (next.square > best * kMargin) {
      continue;
    }
    if (tree_.IsLeaf(next.node)) {
      for (const BoxTree::Item& item : tree_.Items(next.node)) {
        if (SquareTo(item.box, p) > best * kMargin) {
          continue;
        }
        const Vec3d there = NearestOnFacet(p, facets_[item.number]);
        const double square = Dot(p - there, p - there);
        if (square < best) {
          best = square;
          result.point = there;
          result.facet = item.number;
        }
      }
      continue;
    }
    Waiting first{SquareTo(tree_.node(2 * next.node), p), 2 * next.node};
    Waiting later{SquareTo(tree_.node(2 * next.node + 1), p), 2 * next.node + 1};
    if (later.square < first.square) {
      std::swap(first, later);
    }
    waiting.at(count++) = later;
    waiting.at(count++) = first;
  }
  result.distance = std::sqrt(best);
  return result;
}

std::optional<std::uint32_t> SurfaceFinder::FindWithin(const Vec3d& p, double reach,
                                                       std::uint32_t guess) const {
  const double most = reach * reach;
  const auto is_within = [&](std::uint32_t facet) {
    const Vec3d way = NearestOnFacet(p, facets_[facet]) - p;
    return Dot(way, way) <= most;
  };
  if (guess < facets_.size() && is_within(guess)) {
    return guess;
  }
  std::array<std::size_t, 128> waiting;  // Two for each level are enough.
  std::size_t count = 0;
  waiting[count++] = 1;
  while (count > 0) {
    const std::size_t next = waiting.at(--count);
    if (tree_.IsLeaf(next)) {
      for (const BoxTree::Item& item : tree_.Items(next)) {
        if (SquareTo(item.box, p) <= most * kMargin && is_within(item.number)) {
          return item.number;
        }
      }
      continue;
    }
    std::size_t first = 2 * next;
    std::size_t later = first + 1;
    double to_first = SquareTo(tree_.node(first), p);
    double to_later = SquareTo(tree_.node(later), p);
    if (to_later < to_first) {
      std::swap(first, later);
      std::swap(to_first, to_later);
    }
    if (to_later <= most * kMargin) {
      waiting.at(count++) = later;
    }
    if (to_first <= most * kMargin) {
      waiting.at(count++) = first;
    }
  }
  return std::nullopt;
}

}  // namespace mulciber
