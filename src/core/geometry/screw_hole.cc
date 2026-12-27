#include "core/geometry/screw_hole.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <utility>
#include <variant>
#include <vector>

namespace mulciber {
namespace {

constexpr double kInch = 25.4;

constexpr ScrewSize Metric(std::string_view name, const ScrewSize& numbers) {
  ScrewSize result = numbers;
  result.name = name;
  result.cone_degrees = 90;
  return result;
}

constexpr ScrewSize Inch(std::string_view name, const ScrewSize& numbers) {
  return {.name = name,
          .nominal = numbers.nominal * kInch,
          .clearance = numbers.clearance * kInch,
          .head_width = numbers.head_width * kInch,
          .flat_head_width = numbers.flat_head_width * kInch,
          .cone_degrees = 82,
          .nut_width = numbers.nut_width * kInch,
          .nut_height = numbers.nut_height * kInch,
          .insert_hole_width = numbers.insert_hole_width * kInch,
          .insert_length = numbers.insert_length * kInch};
}

// Name, thickness, clearance, socket head, flat head, (cone), nut, its height, insert, its length.
constexpr std::array kSizes = {
    Metric("M2", {"", 2, 2.4, 3.8, 4.4, 0, 4, 1.6, 3.2, 3}),
    Metric("M2.5", {"", 2.5, 2.9, 4.5, 5.5, 0, 5, 2, 4, 4}),
    Metric("M3", {"", 3, 3.4, 5.5, 6.72, 0, 5.5, 2.4, 4, 5.7}),
    Metric("M4", {"", 4, 4.5, 7, 9.4, 0, 7, 3.2, 5.6, 8.1}),
    Metric("M5", {"", 5, 5.5, 8.5, 11.2, 0, 8, 4.7, 6.4, 9.5}),
    Metric("M6", {"", 6, 6.6, 10, 13.44, 0, 10, 5.2, 8, 12.7}),
    Metric("M8", {"", 8, 9, 13, 17.92, 0, 13, 6.8, 9.7, 12.7}),
    Metric("M10", {"", 10, 11, 16, 22.4, 0, 16, 8.4, 0, 0}),
    Metric("M12", {"", 12, 13.5, 18, 26.88, 0, 18, 10.8, 0, 0}),
    Inch("#4", {"", 0.112, 0.1285, 0.183, 0.255, 0, 0.25, 0.098, 0.157, 0.219}),
    Inch("#6", {"", 0.138, 0.154, 0.226, 0.307, 0, 0.3125, 0.114, 0.185, 0.25}),
    Inch("#8", {"", 0.164, 0.18, 0.27, 0.359, 0, 0.344, 0.13, 0.206, 0.312}),
    Inch("#10", {"", 0.19, 0.2055, 0.312, 0.411, 0, 0.375, 0.13, 0.246, 0.375}),
    Inch("1/4\"", {"", 0.25, 0.281, 0.375, 0.531, 0, 0.4375, 0.226, 0.316, 0.5}),
    Inch("5/16\"", {"", 0.3125, 0.344, 0.469, 0.656, 0, 0.5, 0.273, 0, 0}),
    Inch("3/8\"", {"", 0.375, 0.406, 0.562, 0.781, 0, 0.5625, 0.337, 0, 0}),
};

// A multiple of 6, so that nuts have corners.
constexpr std::size_t kSides = 60;

// A closed line around the axis at one height.
struct Ring {
  double z = 0;
  double radius = 0;  // Of the circle, or of the one inside of the six sides.
  bool is_hexagon = false;

  Vec3f Point(std::size_t side) const {
    constexpr double kStep = 2 * std::numbers::pi / static_cast<double>(kSides);
    constexpr double kSixth = std::numbers::pi / 3;
    const double angle = kStep * static_cast<double>(side);
    const double from_middle_of_side = std::remainder(angle, kSixth);
    const double distance = radius / std::cos(is_hexagon ? from_middle_of_side : kStep / 2);
    return {static_cast<float>(distance * std::cos(angle)),
            static_cast<float>(distance * std::sin(angle)), static_cast<float>(z)};
  }
};

// From the bottom to the top.
std::vector<Ring> RingsOf(const ScrewHole& hole) {
  const double inner = (hole.width + hole.allowance) / 2;
  const double outer = (hole.head_width + hole.allowance) / 2;
  const double head = HeadDepth(hole);
  if (head == 0) {
    return {{-hole.depth, inner}, {kAboveFaceMm, inner}};
  }
  if (hole.kind == ScrewHoleKind::kCountersunk) {
    std::vector<Ring> rings;
    if (hole.depth > head) {
      rings = {{-hole.depth, inner}, {-head, inner}};
    } else {
      rings = {{-hole.depth, outer - (outer - inner) * hole.depth / head}};
    }
    rings.push_back({0, outer});
    rings.push_back({kAboveFaceMm, outer});
    return rings;
  }
  const bool is_hexagon = hole.kind == ScrewHoleKind::kNut;
  if (hole.depth <= head) {
    return {{-hole.depth, outer, is_hexagon}, {kAboveFaceMm, outer, is_hexagon}};
  }
  return {{-hole.depth, inner},
          {-head, inner},
          {-head, outer, is_hexagon},
          {kAboveFaceMm, outer, is_hexagon}};
}

}  // namespace

std::span<const ScrewSize> ScrewSizes() { return kSizes; }

bool HasHead(ScrewHoleKind kind) {
  return kind != ScrewHoleKind::kPlain && kind != ScrewHoleKind::kInsert;
}

ScrewHole UsualHole(ScrewHoleKind kind, const ScrewSize& size) {
  // Melted plastic goes under the insert, and the screw may be longer.
  constexpr double kUnderInsert = 1;
  ScrewHole hole;
  hole.kind = kind;
  hole.width = size.clearance;
  hole.cone_degrees = size.cone_degrees;
  const double play = size.clearance - size.nominal;
  switch (kind) {
    case ScrewHoleKind::kPlain:
      break;
    case ScrewHoleKind::kCountersunk:
      hole.head_width = size.flat_head_width;
      break;
    case ScrewHoleKind::kCounterbored:
      hole.head_width = size.head_width + play;
      hole.head_depth = size.nominal;
      break;
    case ScrewHoleKind::kInsert:
      if (size.insert_hole_width > 0) {
        hole.width = size.insert_hole_width;
        hole.depth = size.insert_length + kUnderInsert;
      }
      break;
    case ScrewHoleKind::kNut:
      hole.head_width = size.nut_width;
      hole.head_depth = size.nut_height;
      break;
  }
  return hole;
}

ScrewHole Corrected(ScrewHole hole) {
  constexpr double kSmallest = 0.1;
  constexpr double kLargest = 1000;
  constexpr double kDeepest = 10000;
  constexpr double kMostAllowance = 2;
  hole.width = std::clamp(hole.width, kSmallest, kLargest);
  hole.head_width = std::clamp(hole.head_width, kSmallest, kLargest);
  if (HasHead(hole.kind)) {
    hole.head_width = std::max(hole.head_width, hole.width);
  }
  hole.head_depth = std::clamp(hole.head_depth, kSmallest, kLargest);
  hole.cone_degrees = std::clamp(hole.cone_degrees, 30.0, 150.0);
  hole.allowance = std::clamp(hole.allowance, 0.0, kMostAllowance);
  hole.depth = std::clamp(hole.depth, kSmallest, kDeepest);
  return hole;
}

double HeadDepth(const ScrewHole& hole) {
  // Less than this can't be printed, and would give triangles without an area.
  constexpr double kLeast = 1e-3;
  if (!HasHead(hole.kind) || hole.head_width - hole.width < kLeast) {
    return 0;
  }
  if (hole.kind != ScrewHoleKind::kCountersunk) {
    return hole.head_depth;
  }
  const double half_angle = hole.cone_degrees * std::numbers::pi / 360;
  return (hole.head_width - hole.width) / 2 / std::tan(half_angle);
}

MeshPtr MakeScrewHole(const ScrewHole& hole) {
  assert(hole == Corrected(hole));
  const std::vector<Ring> rings = RingsOf(hole);
  std::vector<Vec3f> vertices;
  for (const Ring& ring : rings) {
    for (std::size_t side = 0; side < kSides; ++side) {
      vertices.push_back(ring.Point(side));
    }
  }
  const auto bottom = static_cast<std::uint32_t>(vertices.size());
  const std::uint32_t top = bottom + 1;
  vertices.push_back({0, 0, static_cast<float>(rings.front().z)});
  vertices.push_back({0, 0, static_cast<float>(rings.back().z)});
  const auto vertex = [](std::size_t ring, std::size_t side) {
    return static_cast<std::uint32_t>(ring * kSides + side % kSides);
  };
  std::vector<Triangle> triangles;
  for (std::size_t side = 0; side < kSides; ++side) {
    triangles.push_back({bottom, vertex(0, side + 1), vertex(0, side)});
    for (std::size_t ring = 0; ring + 1 < rings.size(); ++ring) {
      const std::uint32_t a = vertex(ring, side);
      const std::uint32_t b = vertex(ring, side + 1);
      const std::uint32_t c = vertex(ring + 1, side + 1);
      const std::uint32_t d = vertex(ring + 1, side);
      triangles.push_back({a, b, c});
      triangles.push_back({a, c, d});
    }
    triangles.push_back({top, vertex(rings.size() - 1, side), vertex(rings.size() - 1, side + 1)});
  }
  auto result = Mesh::Create(std::move(vertices), std::move(triangles));
  assert(std::holds_alternative<MeshPtr>(result));
  return std::get<MeshPtr>(std::move(result));
}

}  // namespace mulciber
