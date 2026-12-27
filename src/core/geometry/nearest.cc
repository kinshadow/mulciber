#include "core/geometry/nearest.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>
#include <vector>

#include "core/geometry/box_tree.h"

namespace mulciber {
namespace {

using Segment = std::array<Vec3d, 2>;

// One of them, or both, may be a point.
NearestPoints NearestOnSegments(const Segment& a, const Segment& b) {
  const Vec3d along_a = a[1] - a[0];
  const Vec3d along_b = b[1] - b[0];
  const Vec3d between = a[0] - b[0];
  const double aa = Dot(along_a, along_a);
  const double bb = Dot(along_b, along_b);
  const double ab = Dot(along_a, along_b);
  const double a_between = Dot(along_a, between);
  const double b_between = Dot(along_b, between);
  // Parts of the segments, from 0 to 1.
  double s = 0;
  double t = 0;
  if (aa > 0) {
    const double determinant = aa * bb - ab * ab;
    // If they are parallel, any place is as good.
    s = determinant > 1e-12 * aa * bb
            ? std::clamp((ab * b_between - bb * a_between) / determinant, 0.0, 1.0)
            : 0;
  }
  if (bb > 0) {
    t = std::clamp((ab * s + b_between) / bb, 0.0, 1.0);
  }
  if (aa > 0) {
    s = std::clamp((ab * t - a_between) / aa, 0.0, 1.0);
  }
  return {a[0] + along_a * s, b[0] + along_b * t};
}

// Whether a point of the plane of `facet` is inside it.
bool Contains(const Facet& facet, const Vec3d& normal, const Vec3d& point) {
  for (std::size_t i = 0; i < 3; ++i) {
    const Vec3d& corner = facet.at(i);
    if (Dot(Cross(facet.at((i + 1) % 3) - corner, point - corner), normal) < 0) {
      return false;
    }
  }
  return true;
}

double SquareOf(const Vec3d& v) { return Dot(v, v); }

// Keeps the nearer of two answers.
class Best {
 public:
  void Offer(const NearestPoints& points) {
    const double square = SquareOf(points.on_second - points.on_first);
    if (square < square_) {
      square_ = square;
      points_ = points;
    }
  }
  double square() const { return square_; }
  const NearestPoints& points() const { return points_; }

 private:
  NearestPoints points_;
  double square_ = std::numeric_limits<double>::infinity();
};

// Looks at where the corners and edges of `from` meet the inside of `facet`, or are above it.
template <typename Offer>
void TryInside(const Facet& from, const Facet& facet, const Offer& offer) {
  const Vec3d normal = Cross(facet[1] - facet[0], facet[2] - facet[0]);
  const double square = SquareOf(normal);
  if (square == 0) {
    return;
  }
  std::array<double, 3> heights{};
  for (std::size_t i = 0; i < 3; ++i) {
    heights.at(i) = Dot(from.at(i) - facet[0], normal);
    const Vec3d foot = from.at(i) - normal * (heights.at(i) / square);
    if (Contains(facet, normal, foot)) {
      offer(from.at(i), foot);
    }
  }
  for (std::size_t i = 0; i < 3; ++i) {
    const std::size_t next = (i + 1) % 3;
    const double here = heights.at(i);
    const double there = heights.at(next);
    if ((here < 0 && there > 0) || (here > 0 && there < 0)) {
      const Vec3d through = from.at(i) + (from.at(next) - from.at(i)) * (here / (here - there));
      if (Contains(facet, normal, through)) {
        offer(through, through);
      }
    }
  }
}

double SquareBetween(const Box& a, const Box& b) {
  double result = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    const double gap = std::max({0.0, static_cast<double>(a.minimum.at(i)) - b.maximum.at(i),
                                 static_cast<double>(b.minimum.at(i)) - a.maximum.at(i)});
    result += gap * gap;
  }
  return result;
}

// The facets can't be nearer than this. Seen along the line between their middles, there is a gap.
double LeastBetween(const Facet& a, const Facet& b) {
  const Vec3d along = (b[0] + b[1] + b[2]) - (a[0] + a[1] + a[2]);
  const double a_end = std::max({Dot(along, a[0]), Dot(along, a[1]), Dot(along, a[2])});
  const double b_start = std::min({Dot(along, b[0]), Dot(along, b[1]), Dot(along, b[2])});
  return b_start > a_end ? (b_start - a_end) / Length(along) : 0;
}

std::vector<Box> BoxesOf(std::span<const Facet> facets) {
  std::vector<Box> result(facets.size());
  for (std::size_t i = 0; i < facets.size(); ++i) {
    for (const Vec3d& corner : facets[i]) {
      result[i].Add(ToFloat(corner));
    }
  }
  return result;
}

double LargestIn(const Box& box) {
  double result = 0;
  for (std::size_t i = 0; i < 3; ++i) {
    result = std::max({result, std::abs(static_cast<double>(box.minimum.at(i))),
                       std::abs(static_cast<double>(box.maximum.at(i)))});
  }
  return result;
}

}  // namespace

NearestPoints NearestOf(const Facet& a, const Facet& b) {
  Best best;
  for (std::size_t i = 0; i < 3; ++i) {
    for (std::size_t j = 0; j < 3; ++j) {
      best.Offer(NearestOnSegments({a.at(i), a.at((i + 1) % 3)}, {b.at(j), b.at((j + 1) % 3)}));
    }
  }
  TryInside(a, b, [&](const Vec3d& on_a, const Vec3d& on_b) { best.Offer({on_a, on_b}); });
  TryInside(b, a, [&](const Vec3d& on_b, const Vec3d& on_a) { best.Offer({on_a, on_b}); });
  return best.points();
}

std::optional<NearestPoints> NearestOf(std::span<const Facet> a, std::span<const Facet> b,
                                       const std::function<bool()>& should_stop) {
  constexpr std::size_t kStepsBetweenQuestions = 1024;
  if (a.empty() || b.empty()) {
    return std::nullopt;
  }
  const BoxTree a_tree(BoxesOf(a));
  const BoxTree b_tree(BoxesOf(b));
  // Going for more would mean to look at all pairs of parallel faces.
  const double tolerance = 1e-6 * std::max(LargestIn(a_tree.node(1)), LargestIn(b_tree.node(1)));
  Best best;
  const auto is_too_far = [&](double square) {
    const double wanted = std::sqrt(best.square()) - tolerance;
    return wanted <= 0 || square >= wanted * wanted;
  };

  struct Pair {
    std::size_t a = 1;
    std::size_t b = 1;
    double square = 0;  // Between the boxes.
  };
  const auto pair_of = [&](std::size_t a_node, std::size_t b_node) {
    return Pair{a_node, b_node, SquareBetween(a_tree.node(a_node), b_tree.node(b_node))};
  };
  std::vector<Pair> rest = {pair_of(1, 1)};
  for (std::size_t step = 0; !rest.empty(); ++step) {
    if (step % kStepsBetweenQuestions == 0 && should_stop && should_stop()) {
      return std::nullopt;
    }
    const Pair pair = rest.back();
    rest.pop_back();
    if (is_too_far(pair.square)) {
      continue;
    }
    if (a_tree.IsLeaf(pair.a) && b_tree.IsLeaf(pair.b)) {
      for (const BoxTree::Item& a_item : a_tree.Items(pair.a)) {
        for (const BoxTree::Item& b_item : b_tree.Items(pair.b)) {
          if (is_too_far(SquareBetween(a_item.box, b_item.box))) {
            continue;
          }
          // The exact way takes much longer. Without this, a pin in a hole would take forever,
          // since the gap is the same all around.
          const Facet& a_facet = a[a_item.number];
          const Facet& b_facet = b[b_item.number];
          const double least = LeastBetween(a_facet, b_facet);
          if (!is_too_far(least * least)) {
            best.Offer(NearestOf(a_facet, b_facet));
          }
        }
      }
      continue;
    }
    // Goes on in the one that has more levels left. The nearer half comes first.
    std::array<Pair, 2> halves;
    if (b_tree.IsLeaf(pair.b) || (!a_tree.IsLeaf(pair.a) && pair.a <= pair.b)) {
      halves = {pair_of(2 * pair.a, pair.b), pair_of(2 * pair.a + 1, pair.b)};
    } else {
      halves = {pair_of(pair.a, 2 * pair.b), pair_of(pair.a, 2 * pair.b + 1)};
    }
    if (halves[0].square < halves[1].square) {
      std::swap(halves[0], halves[1]);
    }
    rest.insert(rest.end(), halves.begin(), halves.end());
  }
  return best.points();
}

}  // namespace mulciber
