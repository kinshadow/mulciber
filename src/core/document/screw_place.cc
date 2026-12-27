#include "core/document/screw_place.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>
#include <utility>
#include <vector>

#include "core/document/printed_surface.h"

namespace mulciber {
namespace {

constexpr double kFar = std::numeric_limits<double>::infinity();

// Where a line goes into the material or out of it.
struct Crossing {
  double depth = 0;
  int change = 0;  // 1 or -1.
};

// Seen along the axis, on which side of the line from `a` to `b` a point is. Exactly the opposite
// for the line from `b` to `a`, so that no point is missed between two triangles.
bool IsLeft(const Vec3d& a, const Vec3d& b, double x, double y) {
  const bool is_swapped = std::pair(b.x, b.y) < std::pair(a.x, a.y);
  const Vec3d& from = is_swapped ? b : a;
  const Vec3d& to = is_swapped ? a : b;
  const bool is_left = (to.x - from.x) * (y - from.y) - (to.y - from.y) * (x - from.x) > 0;
  return is_left != is_swapped;
}

// Where the lines at the edge of the hole, and in its middle, go through the material.
class Probe {
 public:
  explicit Probe(double radius) {
    constexpr std::size_t kAround = kLines - 1;
    for (std::size_t i = 0; i < kAround; ++i) {
      // Not where edges of simple shapes are.
      const double angle = 0.1234 + 2 * std::numbers::pi * static_cast<double>(i) / kAround;
      lines_.at(i).x = radius * std::cos(angle);
      lines_.at(i).y = radius * std::sin(angle);
    }
    lines_.back().x = radius * 0.0123;
    lines_.back().y = radius * 0.0045;
  }

  void Add(const Facet& facet) {
    const auto& [a, b, c] = facet;
    const Vec3d normal = Cross(b - a, c - a);
    if (normal.z == 0) {
      return;
    }
    for (Line& line : lines_) {
      const bool is_left = IsLeft(a, b, line.x, line.y);
      if (is_left == IsLeft(b, c, line.x, line.y) && is_left == IsLeft(c, a, line.x, line.y)) {
        const double height =
            a.z - ((line.x - a.x) * normal.x + (line.y - a.y) * normal.y) / normal.z;
        line.crossings.push_back({-height, normal.z > 0 ? 1 : -1});
      }
    }
  }

  // Nothing if no line begins in the material, or one of them doesn't get out.
  std::optional<double> DepthOfWall() {
    constexpr double kNear = 0.05;  // Rough faces are a little off.
    double end = 0;
    double next = kFar;
    for (Line& line : lines_) {
      std::ranges::sort(line.crossings, {}, &Crossing::depth);
      int inside = 0;
      std::optional<double> out;
      for (const Crossing& crossing : line.crossings) {
        if (crossing.depth < -kNear) {
          continue;
        }
        if (inside == 0 && !out && crossing.depth > kNear) {
          break;  // It goes past the edge of the face, or through a hole that is there.
        }
        if (out) {
          next = std::min(next, crossing.depth);
          break;
        }
        inside += crossing.change;
        if (inside <= 0) {
          out = crossing.depth;
        }
      }
      if (inside > 0) {
        return std::nullopt;
      }
      end = std::max(end, out.value_or(0));
    }
    if (end <= 0) {
      return std::nullopt;
    }
    constexpr double kLeast = 0.01;
    return end + std::clamp((next - end) / 2, kLeast, kBehind);
  }

  static constexpr double kBehind = 1;

 private:
  static constexpr std::size_t kLines = 17;

  struct Line {
    double x = 0;
    double y = 0;
    std::vector<Crossing> crossings = {};
  };

  std::array<Line, kLines> lines_;
};

}  // namespace

Matrix4 ScrewToWorld(const ScrewPlace& place) {
  constexpr double kFlat = 0.9999;
  const Vec3d& z = place.outward;
  const Vec3d up = std::abs(z.z) > kFlat ? Vec3d{0, 1, 0} : Vec3d{0, 0, 1};
  const Vec3d x = Normalized(Cross(up, z));
  const std::array columns = {x, Cross(z, x), z, place.point};
  Matrix4 result;
  for (std::size_t i = 0; i < columns.size(); ++i) {
    result.at(0, i) = columns.at(i).x;
    result.at(1, i) = columns.at(i).y;
    result.at(2, i) = columns.at(i).z;
  }
  return result;
}

std::optional<ScrewDepths> DepthsAt(const Scene& scene, const InstanceId& copy,
                                    const ScrewPlace& place, const ScrewHole& hole) {
  const auto object = std::ranges::find(scene.objects, copy.object, &Object::id);
  const auto to_hole = ScrewToWorld(place).Inverse();
  if (object == scene.objects.end() || copy.index >= object->instances.size() || !to_hole) {
    return std::nullopt;
  }
  std::vector<Facet> facets;
  AddPrintedSurface(*object, *to_hole * scene.WorldTransform(object->instances[copy.index]),
                    facets);
  // Where there is a narrower hole already, the head may still stand on something.
  constexpr double kOutside = 1.01;
  Probe at_screw((hole.width + hole.allowance) / 2 * kOutside);
  Probe at_head((hole.head_width + hole.allowance) / 2 * kOutside);
  double lowest = 0;
  for (const Facet& facet : facets) {
    at_screw.Add(facet);
    at_head.Add(facet);
    lowest = std::min({lowest, facet[0].z, facet[1].z, facet[2].z});
  }
  ScrewDepths result{at_screw.DepthOfWall(), Probe::kBehind - lowest};
  if (!result.wall_mm && HasHead(hole.kind)) {
    result.wall_mm = at_head.DepthOfWall();
  }
  return result;
}

}  // namespace mulciber
