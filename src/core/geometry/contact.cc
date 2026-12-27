#include "core/geometry/contact.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "core/geometry/box_tree.h"

namespace mulciber {
namespace {

// Closer than this is touching, since corners of files are no more exact. In millimeters.
constexpr double kTouching = 1e-3;

// Axes with z along the movement.
struct Axes {
  explicit Axes(const Vec3d& direction)
      : z(direction),
        x(Normalized(std::abs(z.z) > 0.7 ? Cross({0, 1, 0}, z) : Cross({0, 0, 1}, z))),
        y(Cross(z, x)) {}

  Vec3d From(const Vec3d& point) const { return {Dot(point, x), Dot(point, y), Dot(point, z)}; }

  Vec3d z;
  Vec3d x;
  Vec3d y;
};

// The facets that look along z, or against it, in these axes.
std::vector<Facet> Facing(std::span<const Facet> facets, const Axes& axes, double side) {
  constexpr double kLeast = 1e-6;
  std::vector<Facet> result;
  for (const Facet& facet : facets) {
    const Facet turned = {axes.From(facet[0]), axes.From(facet[1]), axes.From(facet[2])};
    const Vec3d normal = Cross(turned[1] - turned[0], turned[2] - turned[0]);
    if (normal.z * side > kLeast * Length(normal)) {
      result.push_back(turned);
    }
  }
  return result;
}

double Highest(const Facet& facet) { return std::max({facet[0].z, facet[1].z, facet[2].z}); }
double Lowest(const Facet& facet) { return std::min({facet[0].z, facet[1].z, facet[2].z}); }

// A little larger than the facet, since the tree has fewer digits.
Box BoxAround(const Facet& facet) {
  Box box;
  for (const Vec3d& corner : facet) {
    box.Add(Vec3f{static_cast<float>(corner.x), static_cast<float>(corner.y),
                  static_cast<float>(corner.z)});
  }
  for (std::size_t i = 0; i < 3; ++i) {
    const float margin =
        1e-3F + 1e-6F * std::max(std::abs(box.minimum.at(i)), std::abs(box.maximum.at(i)));
    box.minimum.at(i) -= margin;
    box.maximum.at(i) += margin;
  }
  return box;
}

double CrossFromAbove(const Vec3d& a, const Vec3d& b) { return a.x * b.y - a.y * b.x; }

// Where two facets lie above each other. A convex polygon of which z means nothing.
class Overlap {
 public:
  Overlap(const Facet& a, const Facet& b) {
    for (const Vec3d& corner : a) {
      Add(corner);
    }
    const double turn = CrossFromAbove(b[1] - b[0], b[2] - b[0]) < 0 ? -1 : 1;
    for (std::size_t i = 0; i < 3 && size_ > 0; ++i) {
      const Vec3d along = (b.at((i + 1) % 3) - b.at(i)) * turn;
      KeepLeftOf(b.at(i), along);
    }
  }

  std::span<const Vec3d> corners() const { return std::span(corners_).first(size_); }

  // False if they only touch from the side.
  bool HasWidth() const {
    if (size_ < 3) {
      return false;
    }
    double area = 0;
    double longest = 0;
    for (std::size_t i = 1; i < size_; ++i) {
      const Vec3d along = corners_.at(i) - corners_[0];
      longest = std::max(longest, std::hypot(along.x, along.y));
      if (i + 1 < size_) {
        area += CrossFromAbove(along, corners_.at(i + 1) - corners_[0]) / 2;
      }
    }
    return std::abs(area) > kTouching * longest;
  }

 private:
  // Each of three lines adds no more than one corner to a triangle.
  static constexpr std::size_t kMost = 8;

  void Add(const Vec3d& corner) {
    if (size_ < kMost) {
      corners_.at(size_++) = corner;
    }
  }

  void KeepLeftOf(const Vec3d& start, const Vec3d& along) {
    const std::array<Vec3d, kMost> before = corners_;
    const std::size_t count = size_;
    size_ = 0;
    const auto side = [&](const Vec3d& corner) { return CrossFromAbove(along, corner - start); };
    for (std::size_t i = 0; i < count; ++i) {
      const Vec3d& from = before.at(i);
      const Vec3d& to = before.at((i + 1) % count);
      const double from_side = side(from);
      const double to_side = side(to);
      if (from_side >= 0) {
        Add(from);
      }
      if ((from_side > 0 && to_side < 0) || (from_side < 0 && to_side > 0)) {
        Add(from + (to - from) * (from_side / (from_side - to_side)));
      }
    }
  }

  std::array<Vec3d, kMost> corners_;
  std::size_t size_ = 0;
};

// How high the plane of a facet is at a place that is on it when seen from above.
double HeightAt(const Facet& facet, const Vec3d& place) {
  const Vec3d normal = Cross(facet[1] - facet[0], facet[2] - facet[0]);
  const Vec3d from = place - facet[0];
  const double height = facet[0].z - (from.x * normal.x + from.y * normal.y) / normal.z;
  return std::clamp(height, Lowest(facet), Highest(facet));
}

// How far `below` can rise until it touches `above`. Infinite if it never does, or is already
// beyond it.
double GapBetween(const Facet& below, const Facet& above) {
  constexpr double kNever = std::numeric_limits<double>::infinity();
  const Overlap overlap(below, above);
  if (!overlap.HasWidth()) {
    return kNever;
  }
  double gap = kNever;
  for (const Vec3d& corner : overlap.corners()) {
    gap = std::min(gap, HeightAt(above, corner) - HeightAt(below, corner));
  }
  return gap < -kTouching ? kNever : std::max(gap, 0.0);
}

}  // namespace

std::optional<double> DistanceUntilContact(std::span<const Facet> moving,
                                           std::span<const Facet> still, const Vec3d& direction) {
  const Axes axes(direction);
  std::vector<Facet> fronts = Facing(moving, axes, 1);
  const std::vector<Facet> backs = Facing(still, axes, -1);
  if (fronts.empty() || backs.empty()) {
    return std::nullopt;
  }
  std::vector<Box> boxes;
  boxes.reserve(backs.size());
  for (const Facet& facet : backs) {
    boxes.push_back(BoxAround(facet));
  }
  const BoxTree tree(boxes);
  // Those that are farthest ahead are the likeliest to touch first. After that, little is left to
  // look at.
  std::ranges::sort(fronts, std::ranges::greater{}, Highest);
  double best = std::numeric_limits<double>::infinity();
  for (const Facet& front : fronts) {
    Box swept = BoxAround(front);
    swept.maximum[2] = std::min(swept.maximum[2] + static_cast<float>(best), Box::kFar);
    tree.ForEachMeeting(swept, [&](std::uint32_t number) {
      const Facet& back = backs[number];
      if (Lowest(back) - Highest(front) < best) {
        best = std::min(best, GapBetween(front, back));
      }
    });
    if (best == 0) {
      break;
    }
  }
  return std::isfinite(best) ? std::optional(best) : std::nullopt;
}

}  // namespace mulciber
