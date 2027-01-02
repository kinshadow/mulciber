#include "core/document/palette.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "core/document/paint_tree.h"

namespace mulciber {
namespace {

// For what has no color of its own.
constexpr Color kGray{128, 128, 128, 255};

int SquareDistance(const Color& a, const Color& b) {
  const int red = int{a.red} - int{b.red};
  const int green = int{a.green} - int{b.green};
  const int blue = int{a.blue} - int{b.blue};
  return (red * red) + (green * green) + (blue * blue);
}

// Collects painting in the order of the triangles.
struct Painting {
  std::vector<SurfaceColors::Painted> values;
  std::string text;

  void Add(std::uint32_t triangle, std::string_view tree) {
    values.push_back({triangle, static_cast<std::uint32_t>(tree.size()), text.size()});
    text += tree;
  }
};

// The state with the largest part of a painted triangle.
std::size_t LargestState(std::string_view tree, const std::array<Vec3f, 3>& corners) {
  std::vector<PaintPiece> pieces;
  if (!ReadPaint(tree, corners, pieces)) {
    return 0;
  }
  std::map<std::size_t, double> areas;
  for (const PaintPiece& piece : pieces) {
    const Vec3d a = ToDouble(piece.corners[0]);
    areas[piece.state] +=
        Length(Cross(ToDouble(piece.corners[1]) - a, ToDouble(piece.corners[2]) - a));
  }
  return std::ranges::max_element(areas, {}, [](const auto& entry) { return entry.second; })->first;
}

void SetSurface(Part& part, SurfaceColors colors) {
  part.surface =
      colors.empty() ? nullptr : std::make_shared<const SurfaceColors>(std::move(colors));
}

}  // namespace

std::optional<std::size_t> AddToPalette(Scene& scene, const Color& color) {
  if (scene.filaments.empty()) {
    scene.has_palette = true;
    // Programs with filaments print everything that isn't painted with the first one.
    std::optional<Color> first;
    bool has_plain = false;
    for (const Object& object : scene.objects) {
      for (const Part& part : object.parts) {
        if (part.role == PartRole::kNormal) {
          has_plain = has_plain || !part.color;
          first = first ? first : part.color;
        }
      }
    }
    scene.filaments.push_back(has_plain ? kGray : first.value_or(kGray));
  }
  const auto known = std::ranges::find(scene.filaments, color);
  if (known != scene.filaments.end()) {
    return static_cast<std::size_t>(known - scene.filaments.begin());
  }
  if (scene.filaments.size() >= kMostPaletteColors) {
    return std::nullopt;
  }
  scene.filaments.push_back(color);
  return scene.filaments.size() - 1;
}

std::size_t NearestColor(const std::vector<Color>& colors, const Color& color) {
  const auto nearest = std::ranges::min_element(
      colors, {}, [&color](const Color& other) { return SquareDistance(color, other); });
  return static_cast<std::size_t>(nearest - colors.begin());
}

void AdoptPainting(Object& object, const Scene& source, Scene& scene) {
  const bool uses_filaments = std::ranges::any_of(object.parts, [](const Part& part) {
    return part.filament || (part.surface && !part.surface->painted.empty());
  });
  if (!uses_filaments || source.filaments.empty()) {
    return;
  }
  if (!source.has_palette && !scene.has_palette) {
    // Filaments go by their number, whatever color they have.
    if (scene.filaments.size() < source.filaments.size()) {
      scene.filaments.insert(
          scene.filaments.end(),
          source.filaments.begin() + static_cast<std::ptrdiff_t>(scene.filaments.size()),
          source.filaments.end());
    }
    return;
  }
  const bool can_add = scene.has_palette || scene.filaments.empty();
  std::map<std::size_t, std::size_t> numbers;
  const auto number_in_scene = [&](std::size_t filament) {
    const auto [entry, is_new] = numbers.try_emplace(filament, 0);
    if (is_new) {
      const Color& color = source.filaments[filament];
      const auto added = can_add ? AddToPalette(scene, color) : std::nullopt;
      entry->second = added ? *added : NearestColor(scene.filaments, color);
    }
    return entry->second;
  };
  for (Part& part : object.parts) {
    if (part.filament) {
      // Only a project can have a part with a filament.
      part.color = source.PartColor(part);
      part.filament.reset();
    }
    if (!part.surface || part.surface->painted.empty()) {
      continue;
    }
    SurfaceColors colors;
    colors.corners = part.surface->corners;
    Painting painting;
    for (const SurfaceColors::Painted& item : part.surface->painted) {
      painting.Add(
          item.triangle, RenumberedPaint(part.surface->TextOf(item), [&](std::size_t state) {
            return state == 0 || state > source.filaments.size() ? std::size_t{0}
                                                                 : number_in_scene(state - 1) + 1;
          }));
    }
    colors.painted = std::move(painting.values);
    colors.paint_text = std::move(painting.text);
    SetSurface(part, std::move(colors));
  }
}

Part ForOtherPrograms(const Part& part, const Scene& scene) {
  Part result = part;
  const SurfaceColors old = part.surface ? *part.surface : SurfaceColors{};
  Scene numbers;
  numbers.filaments = scene.filaments;
  numbers.has_palette = true;
  // Colors that were never painted aren't in the palette, and get the most similar one.
  const auto state_of = [&numbers](const Color& color) {
    return NearestColor(numbers.filaments, color) + 1;
  };
  const Color base = part.color.value_or(numbers.filaments.front());
  const std::size_t base_state = state_of(base);
  SurfaceColors colors;
  Painting painting;
  auto corners = old.corners.begin();
  auto painted = old.painted.begin();
  const auto triangles = static_cast<std::uint32_t>(part.mesh->triangles().size());
  for (std::uint32_t i = 0; i < triangles; ++i) {
    std::optional<SurfaceColors::Corners> own;
    std::size_t state = base_state;
    if (corners != old.corners.end() && corners->triangle == i) {
      own = *corners++;
      state = state_of(MeanOf(own->colors));
    }
    if (painted != old.painted.end() && painted->triangle == i) {
      const std::string tree = RenumberedPaint(old.TextOf(*painted++), [state](std::size_t number) {
        return number == 0 ? state : number;
      });
      const Triangle& vertices = part.mesh->triangles()[i];
      const std::size_t largest = LargestState(
          tree, {part.mesh->vertices()[vertices[0]], part.mesh->vertices()[vertices[1]],
                 part.mesh->vertices()[vertices[2]]});
      if (largest > 0 && largest <= numbers.filaments.size()) {
        const Color& color = numbers.filaments[largest - 1];
        own = {i, {color, color, color}};
      }
      painting.Add(i, tree);
    } else if (state > 1) {
      painting.Add(i, WholePaint(state));
    }
    if (own) {
      colors.corners.push_back(*own);
    }
  }
  colors.painted = std::move(painting.values);
  colors.paint_text = std::move(painting.text);
  SetSurface(result, std::move(colors));
  return result;
}

void ReadFromOtherPrograms(Part& part, const std::vector<Color>& palette) {
  if (!part.surface || part.surface->painted.empty() || palette.empty()) {
    return;
  }
  const SurfaceColors& old = *part.surface;
  const std::size_t base = NearestColor(palette, part.color.value_or(palette.front())) + 1;
  const std::string whole_base = WholePaint(base);
  SurfaceColors colors;
  Painting painting;
  auto corners = old.corners.begin();
  const auto keep_corners_before = [&](std::uint32_t triangle) {
    for (; corners != old.corners.end() && corners->triangle < triangle; ++corners) {
      colors.corners.push_back(*corners);
    }
  };
  for (const SurfaceColors::Painted& item : old.painted) {
    keep_corners_before(item.triangle);
    const bool has_corners = corners != old.corners.end() && corners->triangle == item.triangle;
    const std::string_view tree = old.TextOf(item);
    const bool is_divided = IsDivided(tree);
    if (has_corners && !is_divided) {
      colors.corners.push_back(*corners);  // They are more exact.
    } else if (is_divided || tree != whole_base) {
      painting.Add(item.triangle, RenumberedPaint(tree, [base](std::size_t state) {
                     return state == base ? std::size_t{0} : state;
                   }));
    }
    if (has_corners) {
      ++corners;
    }
  }
  std::copy(corners, old.corners.end(), std::back_inserter(colors.corners));
  colors.painted = std::move(painting.values);
  colors.paint_text = std::move(painting.text);
  SetSurface(part, std::move(colors));
}

}  // namespace mulciber
