#include "core/geometry/text_shape.h"

#include <manifold/cross_section.h>
#include <manifold/manifold.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <exception>
#include <map>
#include <optional>
#include <utility>
#include <variant>

namespace mulciber {
namespace {

// How far text goes into its face, or a cut goes over it, so that nothing ends exactly there.
constexpr double kOverlapMm = 0.1;

bool IsUsable(const OutlinePoint& point) {
  constexpr double kFarthest = 1e4;
  return std::abs(point.x) <= kFarthest && std::abs(point.y) <= kFarthest;  // False for NaN too.
}

OutlinePoint Between(const OutlinePoint& a, const OutlinePoint& b, double part) {
  return {a.x + (b.x - a.x) * part, a.y + (b.y - a.y) * part};
}

// How much three points bend.
double Bend(const OutlinePoint& a, const OutlinePoint& b, const OutlinePoint& c) {
  return std::hypot(a.x - 2 * b.x + c.x, a.y - 2 * b.y + c.y);
}

// `tolerance` is how far the straight lines may be from the curve.
manifold::SimplePolygon Straightened(const OutlineLoop& loop, double tolerance) {
  manifold::SimplePolygon result = {{loop.start.x, loop.start.y}};
  OutlinePoint from = loop.start;
  for (const OutlineStep& step : loop.steps) {
    int pieces = 1;
    if (step.is_curve) {
      constexpr double kMostPieces = 100;
      const double bend = std::max(Bend(from, step.first_control, step.second_control),
                                   Bend(step.first_control, step.second_control, step.end));
      pieces = static_cast<int>(
          std::clamp(std::ceil(std::sqrt(0.75 * bend / tolerance)), 1.0, kMostPieces));
    }
    for (int i = 1; i < pieces; ++i) {
      const double part = static_cast<double>(i) / pieces;
      const OutlinePoint a = Between(from, step.first_control, part);
      const OutlinePoint b = Between(step.first_control, step.second_control, part);
      const OutlinePoint c = Between(step.second_control, step.end, part);
      const OutlinePoint point = Between(Between(a, b, part), Between(b, c, part), part);
      result.push_back({point.x, point.y});
    }
    result.push_back({step.end.x, step.end.y});
    from = step.end;
  }
  if (result.size() > 1 && result.front() == result.back()) {
    result.pop_back();
  }
  return result;
}

using Rect = manifold::Rect;

// A letter at its place, in millimeters.
struct Letter {
  std::uint32_t glyph = 0;
  manifold::vec2 place;
  Rect bounds;
};

struct Outlines {
  std::vector<manifold::Polygons> glyphs;  // In millimeters. Empty for a space.
  std::vector<Letter> letters;             // Without spaces.
};

Outlines OutlinesOf(const TextShape& text) {
  constexpr double kToleranceMm = 0.01;
  Outlines result;
  std::vector<Rect> bounds;
  result.glyphs.reserve(text.glyphs.size());
  bounds.reserve(text.glyphs.size());
  for (const Glyph& glyph : text.glyphs) {
    manifold::Polygons& loops = result.glyphs.emplace_back();
    Rect& around = bounds.emplace_back();
    for (const OutlineLoop& loop : glyph) {
      manifold::SimplePolygon& points =
          loops.emplace_back(Straightened(loop, kToleranceMm / text.height_mm));
      for (manifold::vec2& point : points) {
        point *= text.height_mm;
        around.Union(point);
      }
    }
  }
  const double line_height = text.line_height * text.line_distance;
  // Between the top of the first line and the bottom of the last, so that a letter such as "g"
  // doesn't move the others.
  double y = (static_cast<double>(text.lines.size() - 1) * line_height - 1) / 2;
  for (const TextLine& line : text.lines) {
    const double gaps = line.letters > 1 ? (line.letters - 1) * text.letter_gap : 0;
    const double width = line.width + gaps;
    double x = 0;
    if (text.align == TextAlign::kMiddle) {
      x = -width / 2;
    } else if (text.align == TextAlign::kRight) {
      x = -width;
    }
    for (const PlacedGlyph& placed : line.glyphs) {
      if (!result.glyphs[placed.glyph].empty()) {
        const manifold::vec2 place =
            manifold::vec2(x + placed.place.x + placed.letter * text.letter_gap,
                           y + placed.place.y) *
            text.height_mm;
        result.letters.push_back({placed.glyph, place, bounds[placed.glyph] + place});
      }
    }
    y -= line_height;
  }
  return result;
}

// Lists the letters that may touch each other, also over others in between.
std::vector<std::vector<std::size_t>> Groups(const std::vector<Letter>& letters) {
  std::vector<std::vector<std::size_t>> result;
  std::vector<bool> is_known(letters.size());
  for (std::size_t first = 0; first < letters.size(); ++first) {
    if (is_known[first]) {
      continue;
    }
    is_known[first] = true;
    std::vector<std::size_t> group = {first};
    for (std::size_t next = 0; next < group.size(); ++next) {
      for (std::size_t other = first + 1; other < letters.size(); ++other) {
        if (!is_known[other] && letters[group[next]].bounds.DoesOverlap(letters[other].bounds)) {
          is_known[other] = true;
          group.push_back(other);
        }
      }
    }
    result.push_back(std::move(group));
  }
  return result;
}

// Flat sides and corners as Extrude() gives them, from z = 0 up.
struct Solid {
  std::vector<Vec3d> corners;
  std::vector<Triangle> triangles;
};

// Nothing if it can't be made, and an empty one if there is nothing in the outlines.
std::optional<Solid> Raised(const manifold::Polygons& outlines, double depth_mm) {
  // Away with corners that lie so close that they become one when they are stored.
  constexpr double kFinestMm = 0.001;
  const manifold::Polygons clean =
      manifold::CrossSection::NonZero(outlines).Simplify(kFinestMm).ToPolygons();
  Solid result;
  if (clean.empty()) {
    return result;
  }
  const manifold::Manifold solid = manifold::Manifold::Extrude(clean, depth_mm);
  if (solid.Status() != manifold::Manifold::Error::NoError) {
    return std::nullopt;
  }
  const manifold::MeshGL64 output = solid.GetMeshGL64();
  result.corners.reserve(output.NumVert());
  for (std::size_t i = 0; i < output.vertProperties.size(); i += output.numProp) {
    result.corners.push_back(
        {output.vertProperties[i], output.vertProperties[i + 1], output.vertProperties[i + 2]});
  }
  result.triangles.reserve(output.NumTri());
  for (std::size_t i = 0; i < output.triVerts.size(); i += 3) {
    result.triangles.push_back({static_cast<std::uint32_t>(output.triVerts[i]),
                                static_cast<std::uint32_t>(output.triVerts[i + 1]),
                                static_cast<std::uint32_t>(output.triVerts[i + 2])});
  }
  return result;
}

void Append(Solid& to, const Solid& solid, const manifold::vec2& place) {
  const auto first = static_cast<std::uint32_t>(to.corners.size());
  for (const Vec3d& corner : solid.corners) {
    to.corners.push_back(corner + Vec3d{place.x, place.y, 0});
  }
  for (const Triangle& triangle : solid.triangles) {
    to.triangles.push_back({triangle[0] + first, triangle[1] + first, triangle[2] + first});
  }
}

// Every letter that touches no other is made only once for each glyph, since merging takes long.
std::optional<Solid> AllRaised(const TextShape& text, double depth_mm) {
  const Outlines outlines = OutlinesOf(text);
  std::map<std::uint32_t, Solid> single;
  Solid result;
  for (const std::vector<std::size_t>& group : Groups(outlines.letters)) {
    const Letter& first = outlines.letters[group.front()];
    if (group.size() == 1) {
      auto known = single.find(first.glyph);
      if (known == single.end()) {
        auto solid = Raised(outlines.glyphs[first.glyph], depth_mm);
        if (!solid) {
          return std::nullopt;
        }
        known = single.emplace(first.glyph, *std::move(solid)).first;
      }
      Append(result, known->second, first.place);
      continue;
    }
    manifold::Polygons merged;
    for (const std::size_t number : group) {
      const Letter& letter = outlines.letters[number];
      for (manifold::SimplePolygon loop : outlines.glyphs[letter.glyph]) {
        for (manifold::vec2& point : loop) {
          point += letter.place;
        }
        merged.push_back(std::move(loop));
      }
    }
    const auto solid = Raised(merged, depth_mm);
    if (!solid) {
      return std::nullopt;
    }
    Append(result, *solid, {0, 0});
  }
  return result;
}

}  // namespace

TextShape Corrected(TextShape text) {
  constexpr double kSmallest = 0.1;
  constexpr double kLargest = 10000;
  text.height_mm = std::clamp(text.height_mm, kSmallest, kLargest);
  text.depth_mm = std::clamp(text.depth_mm, 0.01, kLargest);
  text.letter_gap = std::clamp(text.letter_gap, -1.0, 10.0);
  text.line_distance = std::clamp(text.line_distance, 0.1, 10.0);
  return text;
}

bool IsValid(const TextShape& text) {
  constexpr std::size_t kMostGlyphs = 5000;
  const auto is_number = [](double value, double least, double most) {
    return value >= least && value <= most;
  };
  std::size_t count = 0;
  for (const Glyph& glyph : text.glyphs) {
    for (const OutlineLoop& loop : glyph) {
      if (!IsUsable(loop.start) || std::ranges::any_of(loop.steps, [](const OutlineStep& step) {
            return !IsUsable(step.first_control) || !IsUsable(step.second_control) ||
                   !IsUsable(step.end);
          })) {
        return false;
      }
    }
  }
  for (const TextLine& line : text.lines) {
    count += line.glyphs.size();
    if (!is_number(line.width, 0, 1e4) || line.letters > kMostGlyphs ||
        std::ranges::any_of(line.glyphs, [&](const PlacedGlyph& placed) {
          return placed.glyph >= text.glyphs.size() || placed.letter >= line.letters ||
                 !IsUsable(placed.place);
        })) {
      return false;
    }
  }
  return count <= kMostGlyphs && !text.lines.empty() && is_number(text.line_height, 0.1, 100) &&
         std::isfinite(text.height_mm) && std::isfinite(text.depth_mm) &&
         std::isfinite(text.letter_gap) && std::isfinite(text.line_distance) &&
         Corrected(text) == text;
}

MeshPtr MakeText(const TextShape& text) {
  try {
    const bool is_on_face = text.use == TextUse::kRaised || text.use == TextUse::kCut;
    auto solid = AllRaised(text, text.depth_mm + (is_on_face ? kOverlapMm : 0));
    if (!solid || solid->triangles.empty()) {
      return nullptr;
    }
    double lowest = 0;
    if (text.use == TextUse::kRaised) {
      lowest = -kOverlapMm;
    } else if (text.use == TextUse::kCut) {
      lowest = -text.depth_mm;
    }
    const double bottom = std::ranges::min(solid->corners, {}, &Vec3d::y).y;
    std::vector<Vec3f> vertices;
    vertices.reserve(solid->corners.size());
    for (const Vec3d& at : solid->corners) {
      vertices.push_back(ToFloat(text.use == TextUse::kStanding
                                     ? Vec3d{at.x, text.depth_mm / 2 - at.z, at.y - bottom}
                                     : Vec3d{at.x, at.y, at.z + lowest}));
    }
    auto mesh = Mesh::Create(std::move(vertices), std::move(solid->triangles));
    return std::holds_alternative<MeshPtr>(mesh) ? std::get<MeshPtr>(std::move(mesh)) : nullptr;
  } catch (const std::exception&) {
    return nullptr;
  }
}

}  // namespace mulciber
