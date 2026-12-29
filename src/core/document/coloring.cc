#include "core/document/coloring.h"

#include <algorithm>
#include <iterator>
#include <memory>
#include <string>
#include <utility>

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
