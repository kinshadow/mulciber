#include "core/document/coloring.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/document/paint_tree.h"

namespace mulciber {
namespace {

void ColorPart(Part& part, const ColorChoice& choice, bool keeps_painting) {
  if (std::holds_alternative<NoColor>(choice)) {
    part.color.reset();
    part.surface = nullptr;
    return;
  }
  if (const auto* const filament = std::get_if<std::size_t>(&choice)) {
    part.filament = *filament;
    part.color.reset();
  } else {
    part.filament.reset();
    part.color = std::get<Color>(choice);
  }
  if (!keeps_painting) {
    part.surface = nullptr;
  }
}

Part* FindPart(Scene& scene, ObjectId id, std::size_t part) {
  const auto object = std::ranges::find(scene.objects, id, &Object::id);
  return object != scene.objects.end() && part < object->parts.size() ? &object->parts[part]
                                                                      : nullptr;
}

// The shares of the corners at a point of their plane. All are positive if it is inside.
std::array<double, 3> SharesAt(const std::array<Vec3d, 3>& corners, const Vec3d& point) {
  const Vec3d across = Cross(corners[1] - corners[0], corners[2] - corners[0]);
  const double size = Dot(across, across);
  if (size == 0) {
    return {-1, -1, -1};
  }
  const auto share = [&](std::size_t from, std::size_t to) {
    return Dot(Cross(corners.at(to) - corners.at(from), point - corners.at(from)), across) / size;
  };
  return {share(1, 2), share(2, 0), share(0, 1)};
}

Color Blended(const std::array<Color, 3>& colors, const std::array<double, 3>& shares) {
  const auto blend = [&](std::uint8_t Color::*channel) {
    double sum = 0;
    for (std::size_t i = 0; i < 3; ++i) {
      sum += colors.at(i).*channel * std::max(shares.at(i), 0.0);
    }
    return static_cast<std::uint8_t>(std::clamp(std::round(sum), 0.0, 255.0));
  };
  return {blend(&Color::red), blend(&Color::green), blend(&Color::blue), 255};
}

}  // namespace

Scene WithObjectsColored(const Scene& scene, const std::set<ObjectId>& objects,
                         const ColorChoice& choice, bool keeps_painting) {
  Scene result = scene;
  for (Object& object : result.objects) {
    if (!objects.contains(object.id)) {
      continue;
    }
    // Something that is only a hole or a modifier still gets the color.
    const bool has_printed =
        std::ranges::find(object.parts, PartRole::kNormal, &Part::role) != object.parts.end();
    for (Part& part : object.parts) {
      if (part.role == PartRole::kNormal || !has_printed) {
        ColorPart(part, choice, keeps_painting);
      }
    }
  }
  return result;
}

Scene WithPartColored(const Scene& scene, ObjectId object, std::size_t part,
                      const ColorChoice& choice, bool keeps_painting) {
  Scene result = scene;
  if (Part* const found = FindPart(result, object, part)) {
    ColorPart(*found, choice, keeps_painting);
  }
  return result;
}

Scene WithTrianglesColored(const Scene& scene, ObjectId object, std::size_t part,
                           std::span<const std::uint32_t> triangles, const ColorChoice& choice) {
  Scene result = scene;
  Part* const found = FindPart(result, object, part);
  if (found == nullptr) {
    return result;
  }
  const SurfaceColors old = found->surface ? *found->surface : SurfaceColors{};
  const auto is_other = [triangles](const auto& item) {
    return !std::ranges::binary_search(triangles, item.triangle);
  };
  SurfaceColors colors;
  std::ranges::copy_if(old.corners, std::back_inserter(colors.corners), is_other);
  const auto add_painted = [&colors](std::uint32_t triangle, std::string_view text) {
    colors.painted.push_back(
        {triangle, static_cast<std::uint32_t>(text.size()), colors.paint_text.size()});
    colors.paint_text += text;
  };
  const auto* const filament = std::get_if<std::size_t>(&choice);
  const std::string paint = filament != nullptr ? WholePaint(*filament + 1) : std::string();
  // Both lists are in order, and so is the result.
  auto next = triangles.begin();
  for (const SurfaceColors::Painted& item : old.painted) {
    for (; filament != nullptr && next != triangles.end() && *next < item.triangle; ++next) {
      add_painted(*next, paint);
    }
    if (is_other(item)) {
      add_painted(item.triangle, old.TextOf(item));
    }
  }
  for (; filament != nullptr && next != triangles.end(); ++next) {
    add_painted(*next, paint);
  }
  if (const auto* const color = std::get_if<Color>(&choice)) {
    const auto middle = static_cast<std::ptrdiff_t>(colors.corners.size());
    for (const std::uint32_t triangle : triangles) {
      colors.corners.push_back({triangle, {*color, *color, *color}});
    }
    std::ranges::inplace_merge(colors.corners, colors.corners.begin() + middle, {},
                               &SurfaceColors::Corners::triangle);
  }
  if (colors != old) {
    found->surface = colors.empty() ? nullptr : std::make_shared<const SurfaceColors>(colors);
  }
  return result;
}

ColorChoice ColorAt(const Scene& scene, const InstanceId& copy, std::size_t part,
                    std::size_t triangle, const Vec3d& point) {
  const auto object = std::ranges::find(scene.objects, copy.object, &Object::id);
  if (object == scene.objects.end() || copy.index >= object->instances.size() ||
      part >= object->parts.size() || triangle >= object->parts[part].mesh->triangles().size()) {
    return NoColor{};
  }
  const Part& found = object->parts[part];
  const Matrix4 world = scene.WorldTransform(object->instances[copy.index]) * found.transform;
  std::array<Vec3d, 3> corners;
  for (std::size_t i = 0; i < 3; ++i) {
    corners.at(i) = world.TransformPoint(
        ToDouble(found.mesh->vertices()[found.mesh->triangles()[triangle].at(i)]));
  }
  // Both lists are in the order of the triangles.
  const auto entry = [triangle](const auto& list) {
    const auto place = std::ranges::lower_bound(
        list, triangle, {}, [](const auto& item) -> std::size_t { return item.triangle; });
    return place != list.end() && place->triangle == triangle ? &*place : nullptr;
  };
  if (found.surface) {
    const auto* const painted = entry(found.surface->painted);
    std::vector<PaintPiece> pieces;
    // Relative to a corner, since the pieces have less exact numbers.
    if (painted != nullptr &&
        ReadPaint(found.surface->TextOf(*painted),
                  {Vec3f(), ToFloat(corners[1] - corners[0]), ToFloat(corners[2] - corners[0])},
                  pieces)) {
      const auto depth = [&](const PaintPiece& piece) {
        return std::ranges::min(SharesAt(
            {ToDouble(piece.corners[0]), ToDouble(piece.corners[1]), ToDouble(piece.corners[2])},
            point - corners[0]));
      };
      const std::size_t state = std::ranges::max_element(pieces, {}, depth)->state;
      if (state > 0 && state <= scene.filaments.size()) {
        return scene.has_palette ? ColorChoice(scene.filaments[state - 1]) : state - 1;
      }
    }
    if (const auto* const colored = entry(found.surface->corners)) {
      return Blended(colored->colors, SharesAt(corners, point));
    }
  }
  if (found.filament && *found.filament < scene.filaments.size()) {
    return *found.filament;
  }
  return found.color ? ColorChoice(*found.color) : NoColor{};
}

bool IsAllPainted(const Part& part) {
  if (!part.surface) {
    return false;
  }
  const std::size_t count = part.mesh->triangles().size();
  std::vector<bool> has_color(count);
  for (const SurfaceColors::Corners& item : part.surface->corners) {
    has_color.at(item.triangle) = true;
  }
  std::vector<PaintPiece> pieces;
  for (const SurfaceColors::Painted& item : part.surface->painted) {
    pieces.clear();
    has_color.at(item.triangle) =
        ReadPaint(part.surface->TextOf(item), {}, pieces) &&
        std::ranges::none_of(pieces, [](const PaintPiece& piece) { return piece.state == 0; });
  }
  return std::ranges::find(has_color, false) == has_color.end();
}

}  // namespace mulciber
