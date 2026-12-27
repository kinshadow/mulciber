#include "core/geometry/shells.h"

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

#include "core/geometry/box_tree.h"

namespace mulciber {
namespace {

constexpr std::size_t kCheckInterval = 4096;

bool Contains(const Bounds& outer, const Bounds& inner) {
  return outer.minimum.x <= inner.minimum.x && outer.minimum.y <= inner.minimum.y &&
         outer.minimum.z <= inner.minimum.z && outer.maximum.x >= inner.maximum.x &&
         outer.maximum.y >= inner.maximum.y && outer.maximum.z >= inner.maximum.z;
}

// Which side of the line from `a` to `b` a point is on, seen from above. Gives exactly the opposite
// for the line from `b` to `a`, so that a line of sight never passes between two triangles.
bool IsLeftOf(const Vec3f& a, const Vec3f& b, const Vec3d& point) {
  const bool is_ordered = a.x < b.x || (a.x == b.x && a.y < b.y);
  const Vec3d low = ToDouble(is_ordered ? a : b);
  const Vec3d high = ToDouble(is_ordered ? b : a);
  const double side = (high.x - low.x) * (point.y - low.y) - (high.y - low.y) * (point.x - low.x);
  return (side > 0) == is_ordered;
}

// True if the line from `point` straight up goes through the triangle.
bool IsBelow(const Vec3d& point, const Vec3f& a, const Vec3f& b, const Vec3f& c) {
  const bool left = IsLeftOf(a, b, point);
  if (IsLeftOf(b, c, point) != left || IsLeftOf(c, a, point) != left) {
    return false;
  }
  const Vec3d normal = Cross(ToDouble(b) - ToDouble(a), ToDouble(c) - ToDouble(a));
  if (normal.z == 0) {
    return false;
  }
  const Vec3d from_a = point - ToDouble(a);
  return -(normal.x * from_a.x + normal.y * from_a.y) / normal.z > from_a.z;
}

// Finds out which closed shells are inside others.
class Nesting {
 public:
  Nesting(std::span<const Vec3f> vertices, std::span<const Triangle> triangles, Shells& shells,
          MemoryBudget& budget, const std::function<void()>& check)
      : vertices_(vertices),
        triangles_(triangles),
        shells_(shells),
        budget_(budget),
        check_(check) {}

  void Find() {
    // Most models have one shell, or shells that are beside each other.
    for (std::uint32_t inner = 0; inner < shells_.shells.size(); ++inner) {
      if (!shells_.shells[inner].is_closed) {
        continue;
      }
      if (inner % kCheckInterval == 0) {
        check_();
      }
      if (MayBeInside(inner)) {
        shells_.shells[inner].around = FindAround(inner);
      }
    }
  }

 private:
  bool MayBeInside(std::uint32_t inner) {
    if (!boxes_) {
      std::vector<Box> boxes;
      boxes.reserve(shells_.shells.size());
      for (const Shells::Shell& shell : shells_.shells) {
        Box box;
        box.Add(ToFloat(shell.bounds.minimum));
        box.Add(ToFloat(shell.bounds.maximum));
        boxes.push_back(box);
      }
      boxes_.emplace(boxes);
    }
    Box box;
    box.Add(ToFloat(shells_.shells[inner].bounds.center()));
    bool result = false;
    boxes_->ForEachMeeting(box, [&](std::uint32_t outer) {
      const Shells::Shell& shell = shells_.shells[outer];
      result = result || (outer != inner && shell.is_closed &&
                          Contains(shell.bounds, shells_.shells[inner].bounds));
    });
    return result;
  }

  std::uint32_t FindAround(std::uint32_t inner) {
    if (!tree_) {
      tree_claim_.emplace(budget_, BoxTree::EstimateBytes(triangles_.size()));
      std::vector<Box> boxes(triangles_.size());
      for (std::size_t i = 0; i < triangles_.size(); ++i) {
        for (const std::uint32_t corner : triangles_[i]) {
          boxes[i].Add(vertices_[corner]);
        }
      }
      tree_.emplace(boxes);
    }
    const Triangle& triangle = triangles_[shells_.shells[inner].first_triangle];
    // Somewhere on the surface, but not where models have corners and edges.
    const Vec3d point = ToDouble(vertices_[triangle[0]]) * 0.4137 +
                        ToDouble(vertices_[triangle[1]]) * 0.3291 +
                        ToDouble(vertices_[triangle[2]]) * 0.2572;
    Box line;
    line.Add(ToFloat(point));
    line.maximum[2] = Box::kFar;
    std::vector<std::uint32_t> hits;
    tree_->ForEachMeeting(line, [&](std::uint32_t number) {
      const std::uint32_t outer = shells_.numbers[number];
      const Triangle& corners = triangles_[number];
      if (outer != inner && shells_.shells[outer].is_closed &&
          IsBelow(point, vertices_[corners[0]], vertices_[corners[1]], vertices_[corners[2]])) {
        hits.push_back(outer);
      }
    });
    std::ranges::sort(hits);
    // What is around another shell encloses more. The number decides between equal ones, or two
    // that lie on each other would each be around the other.
    const auto is_larger = [&](std::uint32_t outer) {
      const double outside = std::abs(shells_.shells[outer].volume_mm3);
      const double inside = std::abs(shells_.shells[inner].volume_mm3);
      return outside > inside || (outside == inside && outer < inner);
    };
    std::uint32_t result = Shells::kNone;
    double smallest = 0;
    for (std::size_t i = 0; i < hits.size();) {
      std::size_t end = i;
      while (end < hits.size() && hits[end] == hits[i]) {
        ++end;
      }
      const Shells::Shell& outer = shells_.shells[hits[i]];
      const double volume = std::abs(outer.volume_mm3);
      if ((end - i) % 2 == 1 && is_larger(hits[i]) &&
          Contains(outer.bounds, shells_.shells[inner].bounds) &&
          (result == Shells::kNone || volume < smallest)) {
        result = hits[i];
        smallest = volume;
      }
      i = end;
    }
    return result;
  }

  std::span<const Vec3f> vertices_;
  std::span<const Triangle> triangles_;
  Shells& shells_;
  MemoryBudget& budget_;
  const std::function<void()>& check_;
  std::optional<BoxTree> boxes_;  // Of the shells.
  std::optional<MemoryClaim> tree_claim_;
  std::optional<BoxTree> tree_;  // Of the triangles. Only made if it is needed.
};

}  // namespace

Shells FindShells(std::span<const Vec3f> vertices, std::span<const Triangle> triangles,
                  std::span<const Side> across, MemoryBudget& budget,
                  const std::function<void()>& check) {
  Shells result(budget);
  result.numbers.assign(triangles.size(), Shells::kNone);
  result.is_turned.assign(triangles.size(), 0);
  BudgetVector<std::uint32_t> waiting(budget);
  waiting.reserve(triangles.size());
  for (std::uint32_t first = 0; first < triangles.size(); ++first) {
    if (result.numbers[first] != Shells::kNone) {
      continue;
    }
    const auto number = static_cast<std::uint32_t>(result.shells.size());
    Shells::Shell shell;
    shell.first_triangle = first;
    const Vec3d start = ToDouble(vertices[triangles[first][0]]);
    shell.bounds = {start, start};
    result.numbers[first] = number;
    waiting.clear();
    waiting.push_back(first);
    // Everything that is reached is added at the end of the list.
    for (std::size_t next = 0; next < waiting.size(); ++next) {
      if (next % kCheckInterval == 0) {
        check();
      }
      const std::uint32_t triangle = waiting[next];
      const bool is_turned = result.is_turned[triangle] != 0;
      for (Side side = triangle * 3; side < triangle * 3 + 3; ++side) {
        const Side other = across[side];
        if (other == kNoSide || other == kManySides) {
          shell.is_closed = false;
          continue;
        }
        const bool is_opposed = SideStart(triangles, side) == SideStart(triangles, other);
        if (result.numbers[other / 3] == Shells::kNone) {
          result.numbers[other / 3] = number;
          result.is_turned[other / 3] = is_turned != is_opposed ? 1 : 0;
          waiting.push_back(other / 3);
        } else if ((result.is_turned[other / 3] != 0) != (is_turned != is_opposed)) {
          shell.is_one_sided = true;
        }
      }
      const Vec3d a = ToDouble(vertices[triangles[triangle][0]]) - start;
      const Vec3d b = ToDouble(vertices[triangles[triangle][1]]) - start;
      const Vec3d c = ToDouble(vertices[triangles[triangle][2]]) - start;
      const double area = Length(Cross(b - a, c - a)) / 2;
      shell.area_mm2 += area;
      shell.volume_mm3 += Dot(a, Cross(b, c)) / 6 * (is_turned ? -1 : 1);
      if (is_turned) {
        shell.is_even = false;
        shell.turned_area_mm2 += area;
      }
      for (const Vec3d& corner : {a, b, c}) {
        shell.bounds = shell.bounds.MergedWith({corner + start, corner + start});
      }
    }
    shell.triangle_count = waiting.size();
    result.shells.push_back(shell);
  }
  if (result.shells.size() > 1) {
    Nesting(vertices, triangles, result, budget, check).Find();
  }
  return result;
}

bool IsPaperThin(const Shells::Shell& shell, double whole_mm) {
  constexpr double kThinnest = 1e-3;
  constexpr double kThinnestPart = 1e-5;  // For models that are tiny, or in the wrong unit.
  // Of a wide and thin box, this is the height.
  return shell.is_closed && !shell.is_one_sided &&
         2 * std::abs(shell.volume_mm3) <=
             std::min(kThinnest, whole_mm * kThinnestPart) * shell.area_mm2;
}

std::uint64_t EstimateShellsBytes(std::size_t triangle_count) {
  // The last is in case that every few triangles are a shell of their own.
  return std::uint64_t{triangle_count} *
             (sizeof(std::uint32_t) * 2 + 1 + sizeof(Shells::Shell) * 2) +
         BoxTree::EstimateBytes(triangle_count);
}

}  // namespace mulciber
